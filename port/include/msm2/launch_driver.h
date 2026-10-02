// Point launch driver side (HeroStateZipToPointLaunchLocal, vtable 0x5464838): the exits of CheckTransitions
// 0x13a5ae0 before the launch jump block, the path block flags 0x13aa810, and the collision tests the driver
// issues: batch B 0x13a8b30 (dodge clear sphere, Update 0x13aa320 with the path clear tests 0x13a9b50) and the
// exit probe 0x13ab030 (from UpdateMotion). Collision requests are answered a frame later through their
// handles. RVAs and fields: docs/re/pointlaunch.md sections 3b and 4.
#pragma once
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/ledge.h"

namespace msm2::launch {

// World, processor and transition calls of CheckTransitions before the launch block. `Tm*` calls request a
// transition and return whether it was taken.
struct ExitQueries {
  virtual bool ProcDone() = 0;              // 0x139ffd0(proc)
  virtual bool ProcE890() = 0;              // 0x139e890(proc)
  virtual uint8_t ProcFfe0() = 0;           // 0x139ffe0(proc)
  virtual bool TmToTarget(uint8_t arg) = 0;  // TM +0x478 0x1120dd0(entity of +0x1d4, arg)
  virtual bool TmFall(const Vec3& v) = 0;   // TM +0xb0 0x1103dc0(&v, 1, 0)
  // Coll_GetResult 0x2beea10 sets the handle to 0xffff whatever it returns; the port does that after each call.
  virtual bool DodgeResult() = 0;           // Coll_GetResult(+0x1c4) != null
  virtual bool PathResult(int i) = 0;       // Coll_GetResult(+0x1c8 + 4i) != null
  virtual float PathFrac0() = 0;            // 0x2bf1a80(result 0, 0)
  virtual bool ProcFlying() = 0;            // 0x13a0090(proc)
  virtual float ProcA0() = 0;               // processor vf20 0x139ab60
  virtual bool Window(int k) = 0;           // 0x13a0000(proc, k)
  virtual bool Tm86e0() = 0;                // 0x11386e0(TM)
  virtual bool PlantedAnim() = 0;           // 0x28cc750 / 0x28cb900(0.1) blend, then 0x11a0420 (+0x3a7 bit 6)
  virtual bool Proc0fd0() = 0;              // 0x13a0fd0(proc)
  virtual bool Tm170(float t) = 0;          // TM +0x170 0x1108b50(t)
  virtual bool TmJump(uint32_t flag) = 0;   // TM +0xe0 TM_TransitionJump(0.2, 0, 0, flag, 0, 0, -1, -1)
  virtual uint8_t ProcFfc0() = 0;           // 0x139ffc0(proc)
  virtual bool TmLedgePerch(uint32_t mode, float dist) = 0;  // TM +0x6d8 0x112e540(entity of +0x1d4, dist, 0, mode, 0)
  virtual bool TargetActive() = 0;          // entity of +0x1d4 (0x28a8970) exists and its +0x10 bit 0 is set
  virtual void TrackerFallMode0() = 0;      // 0xf329f0(tracker, 0, 0, 0)
  virtual Vec3 MoverVelocity() = 0;         // [[driver+0x128]+0xf8] vf16 (excludePlatform 1)
  virtual bool Proc0500() = 0;              // 0x13a0500(proc)
  virtual bool CustomLive() = 0;            // 0x29bd7b0(+0x1b8) != null
  virtual bool CustomActive() = 0;          // 0xf98540(custom)
  virtual bool CustomHandspring() = 0;      // 0xf98530(custom)
  virtual bool LandingLive() = 0;           // EntityHandle_Resolve(+0x2e0) != null
  virtual bool LandingLedgePath() = 0;      // that entity has a LedgePath component (ClassInfo 0xb1f8b70)
  virtual bool ToLedge(uint32_t anim) = 0;  // RequestTransition HeroStateScaledAnimToLedge 0xb238de0 (0x12189f0 data, 0.5)
  virtual bool ToGround() = 0;              // RequestTransition HeroStateScaledAnimToGround 0xb248ab0 (HandSpring_ToGround)
  virtual bool ToVault() = 0;               // RequestTransition HeroStateVaultDismount 0xb24ba40
};

enum class Exit { Stay, Taken, Launch };

// CheckTransitions 0x13a5ae0 up to the launch jump block 0x13a6136: Taken = returns 1, Stay = returns 0,
// Launch = continues with the launch block (LaunchVelocity, then RequestTransition HeroStateJump). Writes the
// driver flags the original writes (+0x3a5 bits 0/2, +0x3a6 bits 5-7, +0x3a8 bit 3).
Exit CheckExits(ZipToPointLaunchLocal& d, ExitQueries& q);

// 0x13aa810: from the three path clear results, +0x3a6 bit 7 |= first result's hit fraction < 1e-4, then
// bit 6 = no result or bit 7.
void PathBlocked(ZipToPointLaunchLocal& d, ExitQueries& q);

// World, processor and camera calls of batch B 0x13a8b30 and Update 0x13aa320.
struct BatchQueries {
  virtual Mat4 Hero() = 0;  // [[driver+0x10]] world matrix (identity 0xa019980 when null)
  // 0x2c00680(world, request type 3 excluding the hero, at, radius, 2, "IssueDodgeClearTest"): handle
  virtual uint32_t DodgeSphere(const Vec3& at, float radius) = 0;
  virtual bool ProcFlying() = 0;   // 0x13a0090(proc)
  virtual bool Window0() = 0;      // 0x13a0000(proc, 0)
  virtual Mat4 ProcTarget() = 0;   // processor vf+0xb0 (target transform +0x1f4)
  virtual Vec3 MoverVelocity() = 0;  // [[driver+0x128]+0xf8] vf16 (excludePlatform 1)
  // Path clear test 0x13a9b50: the curve transform of the target entity (entity of +0x1d4, then its first
  // word; null without either), 0x29e7250(x, p, &t, null, 8) and 0x310f410(x.curve, t), and the sweep
  // 0x2c00900 (request type 5 excluding the hero, flags 2, "IssuePathClearTest").
  virtual const ledge::CurveXform* TargetPath() = 0;
  virtual float PathClosestT(const ledge::CurveXform& x, const Vec3& p) = 0;
  virtual Vec3 PathTangent(const ledge::CurveXform& x, float t) = 0;
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual void EntityMatrices(ZipToPointLaunchLocal& d) = 0;  // 0x13abe50 (UpdateEntityMatrices, launch_enter.h)
  // DepthOfFieldProcessorGame [cache+0x300] (vtable 0x5396338) slot 7 = {0xf, 0, 0xf, 0, range, 0, 1.2, 0}:
  // 0x3392de0(.., -1.0) (set the slot, vf+0x50 blend in) when start, else 0x3393130 (rewrite the slot).
  virtual void DepthOfField(bool start, float range) = 0;
};

// Driver vf+0xd0 0x13a8810: aim offset (-dir, 0.8) from the XZ direction of to-target d, pushed along the path
// side s by the signed max(0.2 - |s.d| - |s.dir|, 0); (0, 0.8, 0) when |d|xz <= 0.001.
Vec3 AimOffset(const Vec3& d, const Vec3& s);

// HeroStateZipToWallLocal's vf+0xd0 0x13b39b0: half its wall vector (+0x3b4, transition data +0x88, target
// entity space) through the target world matrix +0x1dc.
Vec3 WallAimOffset(const ZipToPointLaunchLocal& d, const Vec3& wall);

// 0x13a9b50: sweep test i (radius 0.05) from near p toward the processor target minus +0x334 along its row 2,
// bent by the aim sample and the path side; nothing when p is within 3 m. Handle -> +0x1c8 + 4i.
// wall: the HeroStateZipToWallLocal driver's +0x3b4 vector (its vf+0xd0 is WallAimOffset), null for
// HeroStateZipToPointLaunchLocal.
void PathClear(ZipToPointLaunchLocal& d, const Vec3& p, int i, BatchQueries& q, const Vec3* wall);

// 0x13aa320 (dt already scaled): path handles reset, then up to three path clear tests stepping from the hero
// toward the processor target by min(|mover velocity| * dt, distance * 0.49975), stopping within 3 m.
void Update(ZipToPointLaunchLocal& d, float dt, BatchQueries& q, const Vec3* wall);

// 0x13a8b30, one driver: when the state is active (+0x25 bit 0 set, bit 1 clear) the dodge clear sphere at the
// hero + (0, 1, 0), Update(dt * +0x18), the entity matrices and, unless +0x3a7 bit 4, the camera request
// (global byte 0x99e8328 is 1). +0x3a7 bit 3 marks the camera started.
void BatchB(ZipToPointLaunchLocal& d, float dt, BatchQueries& q);

// World calls of the exit probe 0x13ab030.
struct ProbeQueries {
  virtual Mat4 ProcTarget() = 0;  // processor vf+0xb0 (target transform +0x1f4)
  // Coll_GetResult(&h) (sets h to 0xffff; the port does that), then CollResult_HitPosition(result, 0) when
  // there is a result.
  virtual bool HitPos(uint32_t h, Vec3* pos) = 0;
  // 0x2c00900 (request type 3 excluding the hero, flags 2, "UpdateExitProbe").
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
};

// 0x13ab030 (from UpdateMotion), origin P = processor target position: resets PathDist, WallDist, LedgeHeight
// and +0x1ac to 1e30; with probes pending (+0x1b0) reads the up sweep (+0x1ac = hit height above P) and the
// forward sweeps up to that height (PathDist[i] = XZ distance to the hit, WallDist their minimum, LedgeHeight
// = height of the first miss after a hit); then issues the up sweep (P + 1 to P + 21, radius 0.3) and 8
// forward sweeps (from P + (0, 2 + i, 0) along 16 * ExitDir, radius 0.25), +0x1b0 = 1.
void ExitProbe(ZipToPointLaunchLocal& d, ProbeQueries& q);

// Sounds and the fade object of 0x13aae70 / 0x13abba0. Sounds go through 0x2a3eea0(0xbb51c20, hash, owner
// handle (0x29ba730), ...); SoundParam also sets the result's +0x138 = value and the 0x200 bits at +8/+0x18.
struct DriverFx {
  virtual bool ProcFlying() = 0;  // 0x13a0090(proc)
  virtual void Sound(uint32_t hash) = 0;
  virtual void SoundParam(uint32_t hash, uint32_t value) = 0;
  virtual void Fade(uint32_t handle, float v) = 0;  // 0x2986730(handle) object: +0x270 = +0x274 = v when it resolves
};

// 0x13aae70: 0x44b4f26f once after the jump press (+0x3a4 bit 0), 0x656c004b with +0x138 = that bit once
// within 12 m XZ of the target (+0x3a4 bit 1), 0x568f249b when +0x3a8 bit 7 is set and the processor is not
// flying (clears the bit).
void UpdateSounds(ZipToPointLaunchLocal& d, DriverFx& fx);

// 0x13abba0 (global byte 0x99e8328 is 1): +0x380 += dt; Fade(+0x37c, 0.25 + 0.75 * Sat(+0x380 * 1.81818)).
void UpdateFade(ZipToPointLaunchLocal& d, float dt, DriverFx& fx);

// Engine side of OnExit 0x13a6ba0, in call order. "When present" methods do nothing when their cache object
// ([driver+0x128]+off) is null. Sounds are 0x2a3eea0(0xbb51c20, hash, owner handle, ...); 0x2649effe passes
// the owner in r9 and 1 as the fifth argument, the others 0 and the sixth argument 1.
struct ExitFx {
  virtual void BaseExit() = 0;                     // 0x119f330(driver, next)
  virtual void EndDepthOfField() = 0;              // DepthOfFieldProcessorGame [cache+0x300] vf+0x58(7, -1.0)
  virtual bool CameraManager() = 0;                // [cache+0x108] HeroCameraManager present
  // cm +0x1261 = 1; 0xf73880, 0xf73920 (cm+0xc98); 0xf714b0, 0xf71630 (cm+0x868); +0x830 = 0 (8 bytes),
  // +0x838 = 0; 0x1062330(cm, fx, 0.25); +0xd0 &= 0x5f.
  virtual void ResetCameraManager(uint32_t fx) = 0;
  virtual uint32_t CameraMode() = 0;               // cm +0x790
  virtual void TrackerPerch() = 0;                 // [cache+0x250] when present: 0xf329e0(0.1), 0xf32d20(0.66)
  virtual void CameraF7bfc0() = 0;                 // 0xf7bfc0(cm+0x3a8, 1)
  virtual void CameraF7e040() = 0;                 // 0xf7e040(cm+0x3a8)
  virtual void CameraSet80() = 0;                  // cm +0x80 = 1, +0x84 = 2
  virtual uint32_t CameraTarget(int i) = 0;        // cm +0x220 (0), +0x238 (1)
  virtual void ReleaseCameraTarget(int i) = 0;     // 0x105c380 (0), 0x105c260 (1) (cm, 0, 1)
  virtual void DestroyEntity(uint32_t h) = 0;      // 0x29bd730(&h), which zeroes h
  virtual void HeroF144c5b0() = 0;                 // 0x144c5b0([driver+0x10])
  virtual void Obj60() = 0;                        // [cache+0x60] vf+0x58(0x26, 2) when present
  virtual void ObjA0() = 0;                        // 0xf017b0([cache+0xa0]) when present
  virtual void ResetTracker() = 0;                 // [cache+0x250] when present: 0xf32fd0(0), +0x76e &= 0xef
  virtual void Sound(uint32_t hash) = 0;
  // [cache+0x250] when present: SetReleaseBlend(1, 1), SetJumpBlend(-1, 1), SetF3d0(1), SetF3d8(1),
  // 0xf32450(stick, power).
  virtual void TrackerLaunch(float stick, float power) = 0;
  virtual void PerchLockDelay(float v) = 0;        // 0x10bfb90([cache+0x248] perch targeting, v) when present
  virtual void ConsumeJump() = 0;                  // 0x1056b90([cache+0x68], 0xd69724b0, 0, 0.0, 0) when present
  // Sound 0x66e6ec03 with +0x138 = boostFx and the 0x200 bits. When the target entity (0x28a8970(&+0x1d4))
  // resolves: +0x140 = 0x28a5390(ent), +0x148 = its id ((+8 & 0x7ff) << 20 | (+0xc & 0xfffff)), bits 0x400 and
  // 0x800; returns whether its LedgePath component (0xb1f8b70) exists and 0xf9b220(comp, 0x11) is true.
  virtual bool LaunchSound(uint32_t boostFx) = 0;
  virtual void Focus(float v) = 0;                 // 0x3533d80([cache+0x100], v) when present
  virtual const uint8_t* TraversalConfig() = 0;    // 0x107e070([cache+0x80]); null unless [cache+0x188] too
  virtual void RumbleA(float v) = 0;               // 0x10f1ed0([cache+0x188], v, 0xa, "Zip Launch Exit")
  virtual void RumbleB(float v) = 0;               // 0x10ece70([cache+0x180], v, 0x1a, ...) when present
  virtual const uint8_t* PointLaunchConfig() = 0;  // 0x107dec0([cache+0x80]); null unless [cache+0x108] too
  virtual void CameraShake(uint64_t shake) = 0;    // cm vf+0xc0(&owner, shake, 0, 0, "Point Launch Jump")
};

// 0x13a6ba0. next is the address of the next state's descriptor (0 for none); the camera target release runs
// only when it is not 0xb253ca0.
void OnExit(ZipToPointLaunchLocal& d, uint64_t next, ExitFx& fx);

}  // namespace msm2::launch
