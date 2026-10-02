// HeroStateLedgeCrest (ClassInfo 0xb2383e0): the vault onto a ledge that HTM vf129 0x111d9d0 and the
// AutoLaunchSling CheckTransitions request (zip_crest.h, zip.h LedgeCrestTD). A jump-base state: the processor
// rises on a ballistic arc to a point above the ledge while pushing toward it, the clip is time-scaled to arrive
// with it, and the driver hands over to HeroStateJump once the arc is done. RE notes: docs/re/webzip.md section 1.3.
// Not ported: the camera calls of the driver OnEnter/OnExit ([cache+0x108] +0x80/+0x84, 0xf74520, 0xf73920).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/webline.h"

namespace msm2::zip {

// HeroStateLedgeCrest processor (0x198, vtable 0x5445eb0).
struct LedgeCrestProc {
  uint8_t base[0x108];   // HeroState processor base
  uint32_t ledge_h[2];   // +0x108 td+0x24 perch entity handle
  float ledge_t;         // +0x110 td+0x2c
  uint8_t ledge_flag;    // +0x114 td+0x30
  uint8_t pad115[3];
  Mat4 hero0;            // +0x118 actor matrix at entry
  float g;               // +0x158 gravity of the arc
  float vy;              // +0x15c vertical speed
  uint32_t anim;         // +0x160 td+0x34
  float t_reach;         // +0x164 clip event 0xafea2dde time (0.25 without the clip)
  float t_168;           // +0x168 clip event 0x4ca735f3 time (0.5 without the clip)
  float rate;            // +0x16c clip playback rate
  uint32_t lines[2];     // +0x170 web line handles, ~0 until the batch takes the delayed pair
  uint8_t line_start;    // +0x178 the StartWebLineEvent's HandType still to shoot, 0xff none
  uint8_t line_stop;     // +0x179 the StopWebLineEvent's HandType still to release, 0xff none
  uint8_t pad17a[2];
  Vec3 dir;              // +0x17c td+0x38, the facing passed to MoverStandard_Move
  float height;          // +0x188 td+0x44
  float time;            // +0x18c td+0x48, then the time to the apex vy/g
  float speed;           // +0x190 td+0x4c
  float yoff;            // +0x194 td+0x50, height of the arc's end above the ledge point
};
static_assert(offsetof(LedgeCrestProc, hero0) == 0x118 && offsetof(LedgeCrestProc, dir) == 0x17c &&
              sizeof(LedgeCrestProc) == 0x198);

// HeroStateLedgeCrestLocal driver (0x188, vtable 0x5446020).
struct LedgeCrestDrv {
  uint8_t base[0x140];
  uint32_t anim;         // +0x140 td+0x34
  uint8_t pad144[0x2c];
  uint8_t b170;          // +0x170
  uint8_t pad171[3];
  Vec3 dir;              // +0x174 td+0x38
  float speed;           // +0x180 td+0x4c
  float blend;           // +0x184 1, then twice the processor's apex time
};
static_assert(offsetof(LedgeCrestDrv, dir) == 0x174 && sizeof(LedgeCrestDrv) == 0x188);

// The ledge reference 0xfa5300(out, handle, t, flag, 0): point (+4) and direction (+0x10) of the perch entity's
// ledge (LedgePath geometry, 0xfa9d80; not ported here).
struct LedgeRef {
  Vec3 point, dir;
};

struct LedgeCrestWorld {
  virtual LedgeRef Ledge(const uint32_t handle[2], float t, bool flag) = 0;
  // 0x28ce180(graph, anim, 1) + EntityRegistry_Lookup 0x28b6720: the clip entity of the anim exists.
  virtual bool Clip(uint32_t anim) = 0;
  // EntityConfig_Range 0x3257000(actor, clip, hash): an event time of the clip, negative without the event.
  virtual float ClipRange(uint32_t hash) = 0;
  virtual float ClipDuration() = 0;  // clip entity +0x400
  virtual void Request(uint32_t anim) = 0;  // 0x28c7080(graph, &h, anim, 0, -1, 0): layer 0 at the default blend
  virtual void ClipRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
};

// 0xf3ba10(T, H, dy, &g, &v): launch speed v and gravity g of the arc that rises H above the start and ends dy
// above it, peaking after T + (dy/H)*0.66T when H > 0, else after T.
void JumpArcSolve(float T, float H, float dy, float& g, float& v);
// 0x1216d30(p, out, 1): the arc's end, BasisFromDirPos(ledge point + 0.8 * ledge dir + (0, yoff, 0), p.dir, up).
// Every caller passes 1 and reads only the translation row.
Vec3 LedgeCrestEnd(const LedgeCrestProc& p, LedgeCrestWorld& w);
// 0x1216e50 and the inline copies in 0x12161a0 / 0x12169b0: time until the arc reaches the end height from the
// hero position `a`; 0 when the end is below the hero or vy < -1, FLT_MAX without a root.
float LedgeCrestTimeToEnd(const LedgeCrestProc& p, const Vec3& end, const Vec3& a);

// Processor OnEnter 0x12161a0 (after State_OnEnter). hero: actor matrix ([[p+0x10]], Driver_ActorPosition = row 3).
void LedgeCrestProcEnter(LedgeCrestProc& p, const uint8_t (&td)[0x54], const Mat4& hero, LedgeCrestWorld& w);
// Batch motion 0x12171e0(p, dt * p+0x18): vy -= g*dt with the mean speed as the rise, a push along the ledge's
// forward axis toward the end (at most 12*dt below it, 0.98 of the gap and at most 20*dt past it). Returns the
// displacement of MoverStandard_Move(mover, disp, p.dir, 0, 0). mover74/mover78: MoverStandard +0x74/+0x78.
Vec3 LedgeCrestMotion(LedgeCrestProc& p, float dt, const Mat4& hero, float mover74, float mover78,
                      LedgeCrestWorld& w);
// The clip event callback 0x1216fc0: a StartWebLineEvent 0xc2b52c3b's HandType (event +0x138) goes to line_start,
// a StopWebLineEvent 0x430d2232's to line_stop.
void LedgeCrestLineEvent(LedgeCrestProc& p, uint32_t type, uint8_t hands);
// Batch 0x1216670 after the motion: the first time, the manager's delayed pair becomes lines (0x10ebfb0); line_stop
// releases both; line_start shoots a kind-3 line (HandType 2: slot 0 on lines[1], else slot 1 on lines[0]) at the
// ledge point (0x1216c80: BasisFromDirPos(point, dir, up)'s translation). The joint matrices it also computes
// (0xa8a6e397, 0xbb15a07f) are not used.
void LedgeCrestLines(LedgeCrestProc& p, LedgeCrestWorld& w, webline::StateLineCalls& c);
// OnExit 0x1216580's line part: into a HeroStateJump 0xb245e90 both lines are released together after 0.5 s
// (0x10ebbc0), into anything else (or none) at once.
void LedgeCrestExitLines(LedgeCrestProc& p, bool toJump, webline::StateLineCalls& c);

// Driver OnEnter 0x1217830 (after the base OnEnter 0x3678b70).
void LedgeCrestDrvEnter(LedgeCrestDrv& d, const uint8_t (&td)[0x54]);

// The HeroStateJump data the CheckTransitions writes (0x12dec80 base, type 0x2c via 0x12df2d0).
struct LedgeCrestJump {
  Vec3 dir;          // +0x34 JumpData_SetDirection(d.dir, up)
  float vy;          // +0x58 p.vy
  float hspeed;      // +0x5c d.speed
  float gravity;     // +0x60 p.g
  uint32_t anim;     // +0x2c d.anim
};
constexpr float kLedgeCrestJump64 = 22.0f, kLedgeCrestJump74 = 1.0f, kLedgeCrestJump78 = 0.2f;
constexpr uint8_t kLedgeCrestJumpType = 0x2c;
struct LedgeCrestCheckWorld {
  virtual bool RequestJump(const LedgeCrestJump& j) = 0;  // 0x119fac0(d, HeroStateJump 0xb245e90, data)
};
// CheckTransitions 0x12178f0: nothing while 1e-4 < time to the end < 1000; then blend = 2*vy/g and the Jump
// request.
bool LedgeCrestCheck(LedgeCrestDrv& d, const LedgeCrestProc& p, const Vec3& hero_pos, LedgeCrestWorld& w,
                     LedgeCrestCheckWorld& cw);
// Driver OnExit 0x1217a50: HTT_SetReleaseBlend(tracker, 0.7 * blend, blend).
inline float LedgeCrestExitBlend(const LedgeCrestDrv& d) { return d.blend * 0.7f; }

}  // namespace msm2::zip
