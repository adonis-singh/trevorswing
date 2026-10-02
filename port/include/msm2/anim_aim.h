// AimAngleGeneratorLocal ([cache+0x118]): the hero's look angles. Update 0xf68eb0(aim, snap) runs the prelude
// 0xf699f0 (actor and camera copies, the look origin), then takes its target direction from the first source that
// answers (the id goes to +0x15c; +0x160 masks them, 0 = all), turns it into yaw/pitch in the actor's frame and
// springs +0x17c/+0x180 toward them (snap = 1: set at once). The states read the angles through vf11/vf10 and
// send them to the anim graph as head-look variables.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/stick.h"

namespace msm2::anim {

struct AimGenerator {
  uint8_t head[0x50];   // vtable, +0x10 actor handle, +0x48 HeroPointerCache
  Mat4 actor;           // +0x50 [[+0x10]] transform (.data 0xa019980 identity without one)
  float inv[9];         // +0x90 rows 0..2 of Mat4_Inverse 0x3118560(actor), 3x3
  Mat4 camera;          // +0xb4 [cache+0x108] vf+0x80
  uint8_t padf4[0x24];
  Vec3 origin;          // +0x118 look origin, world
  Vec3 originLocal;     // +0x124 look origin, actor space, springed
  Vec3 joint;           // +0x130 jointWorld through the actor once more
  Vec3 jointWorld;      // +0x13c joint 0x78d9813a, world
  uint8_t pad148[0x14];
  uint32_t source;      // +0x15c source of the last update
  uint32_t mask;        // +0x160 allowed sources, 0 = all
  uint8_t pad164[0x14];
  float timer;          // +0x178 counts down by the frame time
  float yaw, pitch;     // +0x17c, +0x180 radians
  float targetYaw;      // +0x184
  float targetPitch;    // +0x188
  float yawVel, pitchVel;  // +0x18c, +0x190 SpringStep velocities
  float pitchLimit;     // +0x194 degrees, camera source: pitch inside this stays level
  float originVel;      // +0x198 SpringStepV velocity of originLocal
  float sourceTime;     // +0x19c time since the source changed
  float c1, c2, rate;   // +0x1a0 spring of sources 0x400 and 0x200 (c1, c2, degrees/s)
  uint8_t pad1ac[8];
  uint8_t flags;        // +0x1b4 bit 2 moving, 3 fade past the yaw limit, 4 off, 5 camera source looks ahead,
                        // 6 = bit 5 of the last update, 7 stick and camera blended
  uint8_t flags2;       // +0x1b5 bit 0: the next origin snaps
  uint8_t pad1b6[2];
  uint32_t f1b8;        // bit 0: source 0x400, a branch that never runs
  uint16_t f1bc;        // 1: the frame is rebuilt from -row 1 and row 2 (wall crawl)
  uint8_t pad1be[2];
};
static_assert(sizeof(AimGenerator) == 0x1c0 && __builtin_offsetof(AimGenerator, camera) == 0xb4 &&
              __builtin_offsetof(AimGenerator, origin) == 0x118 && __builtin_offsetof(AimGenerator, source) == 0x15c &&
              __builtin_offsetof(AimGenerator, timer) == 0x178 && __builtin_offsetof(AimGenerator, flags) == 0x1b4 &&
              __builtin_offsetof(AimGenerator, f1bc) == 0x1bc);

class AimWorld {
 public:
  virtual ~AimWorld() = default;
  virtual float Dt() = 0;         // State_Dt 0x29ba820(aim)
  virtual float FrameTime() = 0;  // f64 .data 0xc10e6e8, narrowed
  virtual Mat4 ActorTransform() = 0;
  virtual Mat4 Camera() = 0;      // [cache+0x108] vf+0x80
  // Anim_JointMatrix 0x2b15fe0 of joint 0xd3491188, else 0x37519912 (the first the skeleton has, 0x2b16f60 /
  // 0x2b16f20): its translation, actor space. False without either.
  virtual bool HeadPoint(Vec3* p) = 0;
  virtual Vec3 BoundsPoint() = 0;  // Entity_WorldBounds 0x39c130 +0, world
  // Joint 0x78d9813a times the entity matrix (0x2b15fe0 or 0x2b15dc0, then Mat4_Mul 0x31151c0): its translation.
  // False without the joint.
  virtual bool LookJoint(Vec3* p) = 0;
  virtual float YawLimit() = 0;       // .data 0x99c9898 (radians)
  virtual float StickMin() = 0;       // .data 0x99c181c
  virtual float StickDeadZone() = 0;  // .data 0x99c1824
  // Sources the port does not compute (each writes the direction and answers whether it applies):
  virtual bool LookAt(Vec3* dir) = 0;       // 0x200: 0xf68940
  virtual bool Component2b8(Vec3* dir) = 0;  // 0x100: [cache+0x2b8] 0x10912a0, its +0xd0
  virtual bool Combat(Vec3* dir) = 0;       // 1: 0xf68cc0
  virtual bool F67e50(Vec3* dir, float dt) = 0;  // 0x80
  // 0x40: [cache+0x128] with +0x68 in {1, 2}: its point (0x10481a0 ? 0x10483b0 : 0x1048750). False otherwise.
  virtual bool CameraTarget(Vec3* point) = 0;
  virtual bool F686e0(Vec3* dir) = 0;       // 2
  virtual bool F682b0(Vec3* dir) = 0;       // 4
  // Source 0x10's gates: [cache+0xa8] vf+0x60(0x100000) and [cache+0x128] +0x68 (0 without it).
  virtual bool Macro100000() = 0;
  virtual int32_t CameraTargetMode() = 0;
  virtual Vec3 StickWorld(const stick::Args& a, float* mag) = 0;  // StickWorldDirection 0x144e060(actor, ...)
};

// 0xf67810(m, dir, &yaw, &pitch): dir in the frame of m's rows 0..2, yaw = Atan2(x, z), pitch = -Atan2(y, |xz|)
// (+-pi/2 past |y| 0.999, + for y >= 0).
void YawPitch(const Mat4& m, const Vec3& dir, float* yaw, float* pitch);

void AimUpdate(AimGenerator& a, uint8_t snap, AimWorld& w);

// The generator's frame step 0xf69ea0, inlined in its component batch 0xf67600 (the rest is a debug draw): +0x1bc = 1 when [cache+0xa8] vf+0x60(0x4000)
// (`crawl`) and the hero's up ([cache+0xf8] +0x60c) is across world up (0x144eba0), else 0.
void AimFrame(AimGenerator& a, bool crawl, const Vec3& up);

}  // namespace msm2::anim
