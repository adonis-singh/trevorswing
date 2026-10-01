// StickWorldDirection 0x144e060: the left stick as a world direction, magnitude and angle, relative to the
// camera and the actor's up vector. Notes: docs/re/stick.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::stick {

// Arguments 5..13 of 0x144e060(out, actor, float* mag, float* ang, ...).
struct Args {
  bool realign;     // a5: re-level the camera basis to up whenever |camera fwd . up| <= 0.98
  float window;     // a6: Input_Axis averaging window (s)
  float deadzone;   // a7: radial dead zone floor
  const Vec3* up;   // a8: null = the actor's up
  uint32_t hashX;   // a9: input action of the x axis
  uint32_t hashY;   // a10: input action of the y axis
  bool noOverride;  // a11
  bool snap;        // a12: pull the angle toward the 4 stick axes (0x3489b70 with 1.05, 4, 0)
  uint32_t halveAction;  // a13: input action whose binding, while held, halves the magnitude (0 = none)
};
constexpr uint32_t kMoveX = 0x4453c00, kMoveY = 0x73420c96;

// What 0x144e060 reads from the actor and the input system.
class Source {
 public:
  virtual ~Source() = default;
  // Component 0xb1f41a0 (scripted stick, only asked for kMoveX/kMoveY without noOverride): its stored
  // direction +0x48, magnitude +0x58 and angle +0x54. False when the actor has none.
  virtual bool override_stick(Vec3* dir, float* mag, float* ang) = 0;
  // [actor] transform: row 2 and the z scale (+0x78). False when the actor has no transform.
  virtual bool transform(Vec3* row2, float* scaleZ) = 0;
  // Input component 0xb1e7120 present; its device (+0x50) present.
  virtual bool has_input() = 0;
  virtual bool has_device() = 0;
  // Input lock timer [0x14a196420+0x34] and its limit 0x1499e83a0: no stick while timer >= limit.
  virtual float lock_time() = 0;
  virtual float lock_limit() = 0;
  // Input_Axis 0x348aad0(device, hash, window): averaged value of the action's bound axis.
  virtual float axis(uint32_t hash, float window) = 0;
  // Binding of the action on the device (0x29e1050) exists and reads as held (0x29de910(device, binding, 0)).
  virtual bool action_held(uint32_t hash) = 0;
  // Radial dead zone switch 0x14bb50cf9.
  virtual bool radial_deadzone() = 0;
  // Component 0xc22ae20 +0x2f8, (0,1,0) without it.
  virtual Vec3 up() = 0;
  // 0x144d370: camera matrix rows 0..2 (actor transform rows over scale without a camera component).
  virtual Mat3 camera() = 0;
};

// 0x144e060. Writes *mag and *ang when the pointers are non-null and the actor has an input component.
Vec3 StickWorldDirection(Source& src, const Args& a, float* mag, float* ang);

// 0x348a9e0 after its two Input_Axis reads: dead zone 0x348ad30(x, y, inner, outer, deadzone), then
// ang = Atan2(x, y), mag = min(|(x, y)|, 1).
void ReadStick(float x, float y, float inner, float outer, float deadzone, bool radial, float* mag, float* ang);
// 0x348ad30: clamps (x, y) to the unit circle at |x| or |y| >= 0.99, then (radial switch on) remaps each
// axis from its dead zone to `outer`.
void DeadZone(float* x, float* y, float inner, float outer, float deadzone, bool radial);
// 0x3489b70(a, power, n, offset): pulls the angle toward the nearest of n directions starting at offset.
float SnapAngle(float a, float power, uint32_t n, float offset);
// 0x144d500 from 0x144d370's camera rows: rows (side, up, forward) relative to up.
Mat3 CameraBasis(const Mat3& cam, const Vec3& up, bool realign);
// 0xdec1d0: r0 = Norm(r1 x r2), r2 = Norm(r0 x r1) (each flipped to agree with the input row), r1 = Norm(r1).
Mat3 Orthonormalize(const Mat3& m);
// 0x348b030(out, basis, up, ang): side*sin + forward*cos in the plane perpendicular to up, normalized.
Vec3 StickDirection(const Mat3& basis, const Vec3& up, float ang);

}  // namespace msm2::stick
