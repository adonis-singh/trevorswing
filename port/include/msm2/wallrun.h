// MSM2 wall run (Hero::HeroStateWallRunMoveLocal) per-frame motion 0x1428000 and its helpers.
// RE notes: docs/re/wallrun.md. Layout: msm2/wallrun_layout.h.
#pragma once
#include <vector>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

// Animation clip fields read through EntityRegistry_Lookup 0x28b6720(0x14ba9da60, handle).
struct AnimClip {
  uint32_t hash;   // +0x0
  float length;    // +0x400
  float phase;     // +0x3f4
};
// What 0x1424b40 reads from the clip found for a requested hash.
struct AnimClipInfo {
  float length;          // +0x400
  uint32_t n_events;     // 0x3256bd0(actor, clip, 0x3bff28c9, out, 4, 0), <= 4
  float events[4];
  float range[4];        // EntityConfig_Range(actor, clip, 0x54638a5f / 0x3889fb34 / 0x39f3330f / 0x4e54fa8f)
};

// Argument of the facing request 0x28c8f30(hchar, &facing, &req).
struct FacingRequest {
  Vec3 dir;
  float max_rate;    // 100000
  float f10;         // 0
  float f14;         // 1e30
  uint8_t f18, f19, f1a;
};

// Lane markup of the actor: component 0xc20f1e0 -> 0x33ddbe0(c, 0xb262da0) -> record 0x146b7c0.
struct LaneMarkup {
  bool markup;     // 0x33ddbe0 found one
  bool record;     // 0x146b7c0 returned a record
  float angle;     // record+8, degrees
};

// Lane markup through the cached component [cache+0x2f8]: 0x33ddbe0(c, 0xb262da0), record 0x146b7c0 (never null
// when the markup exists).
struct CacheMarkup {
  bool found;
  uint8_t back_off;  // record+0xe: back-off allowed
};

// Side-step record 0xf65510(steering assistant component 0xb1f4dc0): floats at +4, +8, +0xc; the entity handle
// at +0 gives the step axis.
struct SideRecord {
  float f4, f8, fc;
};

// Message Motion sends to its own state (StateDriver_SendMessageA with descriptor [this+0xf8]); parameters in
// this order, facing only when turned.
struct WallRunMessage {
  Vec3 disp;           // 0xcb86ef8f
  uint8_t f21c;        // 0x7786b7be
  Vec3 normal;         // 0x3b88625d
  Vec3 vel_dir;        // 0x8c21510c
  uint32_t side_left;  // 0xbcb74ebf
  uint32_t anim_hash;  // 0xfaf1bd0
  uint8_t f1f6;        // 0x557ddd2b
  uint32_t f1f0;       // 0xc6d5613e
  bool turned;
  Vec3 facing;         // 0xb37847ee
};

// Config blocks the speed step looks up through cache+0x80.
struct SpeedConfigs {
  const WallRunSpeedPair* a;       // 0x107c6f0(cfg_sel0, cfg_sel1)
  const WallRunSpeedPair* b;       // 0x107ce90(cfg_sel0, cfg_sel1)
  const WallRunConfig* run;        // 0x107dd60
  const WallRunAngleConfig* angle; // 0x107d060(cfg_sel0)
};

// Engine state and queries the wall run reads (answered by the host, or replayed from a recording).
struct WallRunWorld {
  virtual float TimeInState() = 0;                    // 0x3673d70(this)
  virtual Vec3 Position() = 0;                        // 0x29ba760(this): actor transform translation
  virtual const Mat4* ActorMatrix() = 0;              // **(this+0x10); null: the identity 0x14a019980
  virtual bool AssistLocked() = 0;                    // 0x1138980(this+0x110)
  // CVCResolver (component 0xc22b880) contact list 0x351f060: field +0x108 of each record (stride 0x134);
  // empty when the component or the list is missing.
  virtual std::vector<float> ResolverContacts() = 0;
  virtual const WallRunSteeringAssistant& SteeringAssistant() = 0;  // component 0xb1f4dc0
  // StateValue clocks (0x3676910).
  virtual float Clock34588b0() = 0;
  virtual double Now() = 0;                           // img+0xc10e6e0
  virtual double Now6f8() = 0;                        // img+0xc10e6f8
  virtual bool EntityClock(const uint32_t* handle, double* t) = 0;  // 0x28a8970(handle) != 0, then 0x28a5340
  // Animation (hchar = [cache+0x50]).
  virtual bool CurrentClip(AnimClip* c) = 0;           // 0x28d2480(hchar+0x70) -> 0x28b6720; false: no clip
  // 0x28ce180(hchar, hash) -> 0x28b6720; when found, fills c and plays it (0x28cc150).
  virtual bool RequestClip(uint32_t hash, AnimClipInfo* c) = 0;
  // Override volume vol = 0x145e650(Position()); the getters are only called when it exists.
  virtual bool HasVolume() = 0;
  virtual uint32_t VolumeAnim() = 0;                   // 0x145eaf0(vol)
  virtual bool VolumeLimitsAngle() = 0;                // 0x145e600(vol)
  virtual float VolumeAngle() = 0;                     // 0x145e3e0(vol)
  virtual uint8_t HeroA0() = 0;                        // byte hchar+0xa0
  virtual uint8_t HeroA8() = 0;                        // byte hchar+0xa8
  virtual float AnimTime() = 0;                        // 0x28cc750(hchar, 0)
  virtual bool RequestFacing(Vec3* facing, const FacingRequest& r) = 0;  // 0x28c8f30(hchar, facing, &r)
  virtual float StateDt() = 0;                         // 0x29ba820(this)
  virtual Vec3 RootMotion() = 0;                       // 0x425ee0(hchar, buf): local delta at buf+0x14
  virtual float TimeInPhase() = 0;                     // 0x3673d20(this, 0)
  virtual const WallRunAngleConfig& AngleConfig(uint8_t sel) = 0;      // 0x107d060([cache+0x80], sel)
  virtual const WallRunAngleConfig& LaneAngleConfig(uint8_t sel) = 0;  // 0x107d060(component 0xb220220, sel)
  virtual Mat4 LaneCamera() = 0;                       // component 0xb21fd70 vf+0x80(&m)
  virtual LaneMarkup Markup() = 0;
  virtual Vec3 ActorForward() = 0;                     // 0x3967b0(actor, buf): row at buf+0x20
  // Input object [owner+0x50]: false without it or without a 0x29e1050 entry, else Input_AnalogAbove(o, e, 0).
  virtual bool ActionHeld(uint32_t hash) = 0;
  virtual bool AssistActive() = 0;                     // 0x1138d30(this+0x110)
  virtual bool AssistHeld() = 0;                       // 0x1138df0(this+0x110)
  // StickWorldDirection(actor, mag, angle, 1, 0.02, 0, 0, 0x4453c00, 0x73420c96, 0, 1, 0xcf8dea56); mag and
  // angle are the driver fields (in/out), angle may be null.
  virtual Vec3 StickWorld(float* mag, float* angle) = 0;
  virtual float InputQuery() = 0;                      // InputQueryByHash(actor, 0.1, 0x4453c00, 0x73420c96, 0xcf8dea56)
  virtual float VolumeStickFloor() = 0;                // 0x145e9b0(vol)
  virtual Mat4 CameraMatrix() = 0;                     // 0x2985240(0x149efee10, &m, 0, 0, 1)
  virtual CacheMarkup BackOffMarkup() = 0;
  // 0xf331d0(actor, &normal, &vel_dir, &dir): copies the vectors to component 0xb1f3990 +0x104/+0x110/+0x11c.
  virtual void WallInfo(const Vec3& normal, const Vec3& vel_dir, const Vec3& dir) = 0;
  virtual double GameDt() = 0;                         // img+0xc10e6e8
  virtual bool ReadSideRecord(SideRecord* r) = 0;         // 0xf65510(component 0xb1f4dc0); false: none
  // Row 0 of the side record entity's matrix (0x28a8970(record) -> [entity]; the identity 0x14a019980 without
  // one).
  virtual Vec3 SideAxis() = 0;
  virtual bool VolumeUpSpeed(float* v) = 0;            // 0x145f0e0(vol, v), *v preset to 0
  virtual void MoverClearFlag() = 0;                   // [cache+0xf8]+0x154 &= ~1
  // HeroMoverManager [cache+0xf0]: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void MoverFeet(const Vec3& v) = 0;
  virtual void CameraPush(const Vec3& v) = 0;          // HeroCameraManager [cache+0x108]: +0x13c = v, u16 +0x148 = 0
  virtual void CameraClearE64() = 0;                   // HeroCameraManager byte +0xe64 = 0
  virtual void SendMotion(const WallRunMessage& m) = 0;
  // OnEnter.
  virtual bool CacheActionHeld(uint32_t hash) = 0;     // as ActionHeld with the input object [[cache+0xa0]+0x50]
  // HeroAbilityLock [cache+0x60] IndexLockComponent::vf10 0x33cf040(1, 3, 0.0f): counted lock 1 of set 3.
  virtual void AbilityLock() = 0;
  virtual void CameraEnterFlags() = 0;                 // HeroCameraManager: +0xd0 |= 0x80, u32 +0x80 = 1, +0x84 = 2
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;    // 0x34d2e50(&ref, &out): entity handle id, 0 unresolved
  // 0x28a8970(&handle) -> entity -> [entity]: matrix at +0, scale at +0x70. False without entity or transform.
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;  // W ? 0xf55f30(W, .., 0)
  virtual void Cache2d8Enter() = 0;                    // [cache+0x2d8] ? 0xf1ec40(c)
  virtual bool ManagerVelocity(Vec3* v) = 0;           // HeroMoverManager [cache+0xf0] ? 0x10ba910(m), v = m+0xd24
  virtual uint8_t AssistSelector() = 0;                // 0x11389b0(this+0x110)
  virtual Vec3 MoverVelocity() = 0;                    // [cache+0xf8] vf+0x80(m, &v, 1)
  virtual float WallInfoF128() = 0;                    // [cache+0x250] ? +0x128 : 0
  // 0x29ba730(this, &h); 0x2a3eea0(0x14bb51c20, 0x70e48e0e, h, &h, 1, 0, 0, 0, 0, 0.0f, 0.0f, 0, 0).
  virtual void ImpactSound() = 0;
  virtual void Cache2d8Mode() = 0;                     // [cache+0x2d8] ? u32 +0x240 = 2
  // HeroCameraManager: unless 0x105e290(c), 0x1060790(c, &vel_dir); then vf+0x80(c, &m).
  virtual Mat4 CameraEnter(const Vec3& vel_dir) = 0;
  virtual void CameraSetE64() = 0;                     // HeroCameraManager byte +0xe64 = 1
  // [cache+0x250] (no null check): +0x104 = normal, +0x110 = vel_dir; returns +0x3bc.
  virtual float EnterWallInfo(const Vec3& normal, const Vec3& vel_dir) = 0;
  virtual SpeedConfigs Configs(uint8_t sel0, uint8_t sel1) = 0;
  // Batch.
  virtual float RefreshPeriod() = 0;                   // f32 0x99e8388 (0.1 in the image)
  // Message [this+0xf0] (0x3536d00(msg, actor, 0)) with 0xe3c752bb = since (0x3678d40) and 0x7786b7be = f21c,
  // sent by 0x3678e20(this, &msg).
  virtual void SendRefresh(float since, uint8_t f21c) = 0;
};

// ActorMatrix, or the identity 0x14a019980 when the actor has no transform.
const Mat4& ActorOrIdentity(WallRunWorld& w);
// 0x3676910 StateValue::Set(sv, v).
void SetStateValue(WallRunStateValue& sv, uint8_t v, WallRunWorld& w);
// 0x3676890: max(clock - sv.time, 0).
float StateAge(const WallRunStateValue& sv, WallRunWorld& w);
// 0x1424b40(this, hash, t, flag): look up and play the clip; event/range/length fields. False: no clip.
bool RequestAnim(WallRunMove& d, uint32_t hash, float t, bool flag, WallRunWorld& w);
// 0x1427500: anim_hash = the volume's animation or 0x3397cc6a, anim stage 2.
void AnimLoop(WallRunMove& d, WallRunWorld& w);
// 0x1427ce0: animation stage machine (stages 0..5 of d.anim).
void Anim(WallRunMove& d, WallRunWorld& w);
// 0x1424d10(this, &vel, &facing, &turned, dt): in anim stages 1 and 4, turn the facing before anim_range0 and
// take the velocity from root motion before anim_range1 (speed = |vel| / max(dt, 0.01)).
void Facing(WallRunMove& d, Vec3* vel, Vec3* facing, uint8_t* turned, float dt, WallRunWorld& w);
// 0x1429030(this, dt): wall run button and release time, stick (with the input query, the hold timer238 and
// the volume floor), reversal, and the back-off from the wall (anim 0x2cd84374 after 0.1 s, else the stick
// is turned to the run direction).
void Input(WallRunMove& d, float dt, WallRunWorld& w);
// 0x1423c00(out, actor, &normal, angle, sel, 0): steering target direction on the wall for stick angle `angle`
// (radians) relative to the camera, banded at 10/65/150/165 degrees, bent toward the camera-based direction
// unless a lane markup limits it. The wall run only calls it with the last argument 0.
Vec3 Lane(const Vec3& normal, float angle, uint8_t sel, WallRunWorld& w);
// 0x1429b30(this): pulls vel_dir toward the horizontal by the steering assistant values, then the override
// volume's angle limit (rotation about the wall normal).
void VolAngle(WallRunMove& d, WallRunWorld& w);
// 0x14233c0(this, dt): steer vel_dir toward Lane() with RotateToward (angular velocity speed_angle), limit the
// downward pitch, then VolAngle. Without steering stick_dir = vel_dir.
void Steer(WallRunMove& d, const WallRunProbe& probe, float dt, WallRunWorld& w);
// 0x3113950(out, from, to, c, dt): rotates from toward to about their cross product by
// WrapPi(WrapPi(angle)*(1 - crt_expf(c*dt))), then Norm.
Vec3 BlendDir(const Vec3& from, const Vec3& to, float c, float dt);
// 0x1425510(this, dt): follow the probed wall. Wall lost (dist_check) when the probe is invalid, its normal is
// off or the distance exceeds lost_dist; pull back above pull_start (f42c, pull_speed, f428); otherwise the
// wall distance springs toward the probe samples, w374 turns toward their weighted normal, point/normal are
// rebuilt from the probe point and vel_dir is blended onto the wall plane.
void Follow(WallRunMove& d, const WallRunProbe& p, const WallRunConfig& c, float dt, WallRunWorld& w);
// 0xf656a0(assistant, &dir, &amount, &f35c, &f360): false when |f364| <= 1e-4 (outputs untouched).
bool ReadAssistant(const WallRunSteeringAssistant& c, Vec3* dir, float* amount, float* f35c, float* f360);
// 0x1427620(this, &dir, amount, gap): side-step setup and anim state 3.
void SideStep(WallRunMove& d, const Vec3& dir, float amount, float gap, WallRunWorld& w);
// 0x1429e50(this): steering assistant pull (pull_dir/rate/valid), may reset vel_dir to up and start a side step.
void AssistantPull(WallRunMove& d, WallRunWorld& w);
// 0x142a110(this, a, b): exit flags from time in state, ground contact, character contacts and the distance
// from the wall frame line.
void ExitChecks(WallRunMove& d, const WallRunMover& m, WallRunWorld& w, float a, float b);

// 0x1426cc0: wall frame -> world for the paired vectors (directions by rows +0x144/+0x154/+0x164, points also
// + translation +0x174), then normal = the (x, 0, z) normalize of itself.
void ToWorld(WallRunMove& d);
// 0x1426590: world -> wall frame (rows +0x184/+0x194/+0x1a4, points minus translation +0x174 first).
void ToLocal(WallRunMove& d);
// 0x14237c0(out, a, b, t): out[i] = (b[i] - a[i])*t + a[i] for the 14 floats at byte +0x08..+0x40 of each block.
void Lerp14(float* out, const float* a, const float* b, float t);
// 0x1414020(cache): W ? W[+0x1c84] : max(cfg[+0xb4] - (cfg[+0xb0] - mover[+0x78]), 0), cfg = 0x107dd60(cache+0x80).
float Clearance(float cfg_b0, float cfg_b4, float mover_78, const float* w_1c84);
// 0x1413b90(out, a, b): side = b's horizontal perpendicular facing a, t = |angle of a about up = b| / 90 deg
// (saturated), returns SlerpDir(-b, side, t).
Vec3 TurnAway(const Vec3& a, const Vec3& b);

// 0x14249a0: Lerp14(Lerp14(a.lo, a.hi, s), Lerp14(b.lo, b.hi, s), max(vel_dir.y, 0)),
// s = Ramp(stick_mag, run.stick_lo, run.stick_hi). The vtable field of the result is 0.
WallRunSpeedSetup SpeedSetup(const WallRunMove& d, const SpeedConfigs& c);
// 0x1423940(this, dt): entry floor, settle target (scaled by the speed_angle ramp), settle hold timer, and
// MoveTowards of speed at SettleAccel (below target) or the gap/ramp-scaled deceleration. Returns the speed.
float Speed(WallRunMove& d, const SpeedConfigs& c, float dt);

// 0x1428000 (vf of HeroStateWallRunMoveLocal, this, dt): one wall run frame: timers, Input, Anim, Speed, Follow,
// side step from the assistant record or its countdown, ExitChecks; unless exiting: velocity (volume up speed),
// Facing, side step / pull, displacement toward the wall, Steer, AssistantPull, clearance, mover feet, camera
// push, the motion message, run_dist, f300 countdown, ToLocal. probe = [cache+0x290], m = [cache+0xf8].
void Motion(WallRunMove& d, const WallRunProbe& probe, const WallRunMover& m, const SpeedConfigs& c, float dt,
            WallRunWorld& w);

// 0x14142d0 (base vf19): wall frame = the wall entity's matrix with rows divided by its scale (identity without
// one), to_local = Inverse(to_world).
void WallFrame(WallRunMove& d, WallRunWorld& w);
// The matrices of 0x14142d0 from the wall entity's matrix x (null without one) and scale s.
void WallFrameOf(const Mat4* x, const Vec3& s, Mat4* to_world, Mat4* to_local);
// The base wall frames 0x1413920 (processor vf20) and 0x14142d0 (driver vf19) of a state s with wall_handle,
// to_world and to_local; C has bool WallTransform(uint32_t handle, Mat4*, Vec3* scale).
template <class S, class C>
void BaseFrame(S& s, C& c) {
  Mat4 x;
  Vec3 sc;
  const bool ok = c.WallTransform(s.wall_handle, &x, &sc);
  WallFrameOf(ok ? &x : nullptr, sc, &s.to_world, &s.to_local);
}
// 0x14245e0: head-on entry: vel_dir.y <= 0.8, the mover velocity at least 12 (unless f2f0) and horizontally
// at least 0.1, and both it and the camera forward point into the wall (dot <= -0.5 against the normal, l398
// and l3a4 in world space).
bool HeadOn(const WallRunMove& d);
// 0x1420fe0 (vf10), on every activation before OnEnter: resets the driver's per-entry fields (exit flags 0, f22a 1,
// timers, anim stage 0 on the entity clock of handle, the actor's 0x29ba730) and moves the mover's +0x154 bit 18
// (mover_flags) into mover_f18. The base's message ids and hero cache pointers (0x119f2a0) are not ported.
void Activate(WallRunMove& d, uint32_t handle, uint32_t& mover_flags, WallRunWorld& w);
// 0x14211e0 (vf11, this, q) after the base 0x1414180: copies the request, the wall frame, the entry speed
// (mover velocity along vel_dir, or the request's), the impact sound, normal, Input, the speed setup, the
// point and displacement toward the actor, camera and wall info.
void OnEnter(WallRunMove& d, const WallRunEnterRequest& q, WallRunWorld& w);

// The fields CheckTransitions writes into the HeroStateWallRunCornerHook request (0xb25d9a0, ctor 0x1415c90).
struct WallRunCornerHookRequest {
  Vec3 point;    // +0x24 w3d4
  Vec3 dir;      // +0x30 l3a4 rotated by the wall frame
  Vec3 vel_dir;  // +0x3c
  Vec3 cam_dir;  // +0x48 enter camera forward, XZ normalized
  float f54;     // +0x54 15
};

// What CheckTransitions calls beyond WallRunWorld. The Try* calls are HeroTransitionManager [this+0x110]
// slots (vtable 0x542ebe0); each returns true when it requested its state. Vector arguments are passed by
// pointer, into the driver where they name a driver field.
struct WallRunExits {
  virtual bool TrySwim() = 0;  // +0x700 0x112ede0(0x7855324c, 0, {0, 0, 0, 0, 0, 1, 1, 0})
  virtual bool TryWallRunJump(const Vec3& normal, const Vec3& vel_dir, float speed) = 0;  // +0x5e8 0x1129240
  virtual bool TryWallRunLeap() = 0;                                                       // +0x5d0 0x1128640
  virtual bool TryPointLaunch() = 0;                                // +0x400 0x111cb10(0x4000, 0)
  virtual bool TryVent(const Vec3& dir) = 0;                        // +0x3f8 0x111c640(0x4000, &dir)
  virtual bool TryJump(const Vec3& vel_dir, const Vec3& normal, bool a, bool b) = 0;  // +0x2c0 0x1111680
  virtual bool TryAnimToVaultable(const Vec3& point, const Vec3& normal, const uint32_t& handle,
                                  const Vec3& vel_dir) = 0;           // +0x618 0x112a780
  virtual bool TryCornerSling(const Vec3& vel_dir, const Vec3& dir, Vec3& w3bc) = 0;  // +0x5d8 0x1128820(.., 0)
  // +0x70 0x1103340(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool TryRun() = 0;
  // +0x68 TM_TransitionIdle 0x1103080(0, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool TryIdle() = 0;
  virtual bool Try7a0(const Vec3& v) = 0;                           // +0x7a0 0x11319b0(1, &v)
  virtual bool TryTopMount(const Vec3& normal, const Vec3& vel_dir, float speed, bool low) = 0;  // +0x5f0
  virtual bool TryToLedge(const Vec3& normal, const Vec3& vel_dir) = 0;                          // +0x5f8
  virtual bool TryAnimToWallRun(const Vec3& normal, const Vec3& vel_dir, uint32_t handle, float speed,
                                float time) = 0;                    // +0x630 0x112b2b0
  virtual bool TryFallReact(const Vec3& point, const Vec3& normal) = 0;  // +0x638 0x112b5c0
  virtual bool TryTunnel() = 0;                                     // +0x450 0x111fcb0(1, 0, 0)
  virtual bool TryYankCollectible() = 0;                            // +0x250 0x110c770
  virtual bool TryWallRunMove(const Vec3& normal, const Vec3& vel_dir, float run_dist) = 0;  // +0x5e0 0x1128a70
  virtual uint32_t Tm7c0() = 0;                // HeroTransitionManager u32 +0x7c0
  virtual uint32_t Tm7d0() = 0;                // HeroTransitionManager u32 +0x7d0
  virtual bool JumpButton() = 0;               // 0x1138710(tm): 0x10569d0([tm+0x60], 0x5f911068, 0.2, 0.33, 0, 0)
  virtual void JumpButtonConsume() = 0;        // 0x11396c0(tm, 0x5f911068, 0.0)
  virtual void ProbeCollect() = 0;             // 0xf4fd90(W): collects the probe results into W
  virtual void MoverVelocityWithPlatform() = 0;  // [cache+0xf8] vf+0x80(m, &v, 0); v unused
  virtual float MoverF6e0() = 0;               // [cache+0xf8] f32 +0x6e0
  virtual bool LaneJump() = 0;                 // driver vf+0xb8 0x1414990(&stick_dir, &point, &normal)
  virtual bool LaneJumpDodge() = 0;            // driver vf+0xc0 0x1414cb0(&stick_dir, &point, &normal)
  virtual bool LedgeCheck() = 0;               // 0x1427930(this)
  virtual bool RequestCornerHook(const WallRunCornerHookRequest& q) = 0;
  // HeroStateWallRunIdle (0xb25df00): ctor 0x1417d70, 0x14140a0(&q, &point, &normal, handle) converts the
  // point and normal into the wall entity's space, 0x1417eb0(&q, &vel_dir) the direction.
  virtual bool RequestIdle(uint32_t handle, const Vec3& point, const Vec3& normal, const Vec3& vel_dir) = 0;
  // Actor component HeroTraversalTargeting (0xb223dd0) with byte +0x15040 set and 0x1148a40([cache+0x258]) =
  // p: from = component +0x15024, to = p+4.
  virtual bool PortalTarget(Vec3* from, Vec3* to) = 0;
  virtual bool RequestPortal(const Vec3& from, const Vec3& to) = 0;  // HeroStateEnterPortal 0xb232b60, ctor 0x11d3400
};

// 0x1422150 (vf12, this): the wall run's exits in the original order. True: a transition was requested
// (exit_blend and jump_exit say how). probe = [cache+0x290].
bool CheckTransitions(WallRunMove& d, const WallRunProbe& probe, WallRunExits& x, WallRunWorld& w);

// The engine side of OnExit 0x1422f60. Each call does nothing when its cache slot is null.
struct WallRunExitCalls {
  virtual void BaseExit() = 0;                  // HeroStateBaseLocal::OnExit 0x119f330(this, next)
  virtual void AbilityUnlock() = 0;             // HeroAbilityLock [cache+0x60] vf+0x58(1, 3)
  virtual void Cache2d8Exit() = 0;              // [cache+0x2d8] 0xf20c50: u32 +0x24c decremented down to 0
  virtual void ClearD8870() = 0;                // [cache+0xd8] u32 +0x870 = 0
  virtual void MoverSetFlag(uint32_t bit) = 0;  // [cache+0xf8] +0x154 |= bit
  virtual void MoverClearFlag(uint32_t bit) = 0;  // [cache+0xf8] +0x154 &= ~bit
  virtual void ManagerExit(float t) = 0;        // 0x14156a0: HeroMoverManager [cache+0xf0] vf+0x70(m, t)
  // HeroCameraManager [cache+0x108]: +0xd0 &= 0x5f, u64 +0x13c = 0, u32 +0x144 = 0, 0x1060790(c, &zero).
  virtual void CameraExit() = 0;
  virtual void CameraClearE64() = 0;            // HeroCameraManager byte +0xe64 = 0
  virtual void TrackerJumpBlend(float t) = 0;   // HeroTraversalTracker [cache+0x250]: HTT_SetJumpBlend 0xf33280(trk, t, t)
  // HTT_SetReleaseBlend 0xf33110(trk, 1, 1), HTT_SetF3d0 0xf332d0(trk, 1), HTT_SetF3d8 0xf32890(trk, 1).
  virtual void TrackerJumpExit() = 0;
  // 0x29ba730(this, &h); 0x2a3eea0(0x14bb51c20, 0x9d2744ef, h, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0).
  virtual void ExitSound() = 0;
};

// 0x1422f60 (vf13, this, next): base 0x1414280 (base exit, unlock, [cache+0x2d8] exit), mover flags, manager
// exit, unlock again, camera reset, tracker blends from exit_blend / jump_exit, and the exit sound after a
// character contact when there is a next state.
void OnExit(const WallRunMove& d, bool has_next, WallRunExitCalls& x);

// 0x1423230 (batch +0x18 of the wall run proc: drivers, count, dt) for one driver: when batch_flags has bit 0
// and not bit 1, vf19 0x1423160 (WallFrame, ToWorld; its dt * time_scale argument is unused), then after 0.005 s
// in the state the refresh message once the time since the last message (0x3678de0, 1e6 for msg_time -1) is
// above RefreshPeriod. 0x3678e20 stamps msg_time with the clock (its 0x7e-byte size limit is far above this
// message).
void Batch(WallRunMove& d, WallRunWorld& w);

// 0x141faa0 (HeroStateWallRunMove vf10) with its base 0x1413780, on every activation before OnEnter: +0x100 = 0,
// identity at +0x104 and in frame, the receiver's animation fields reset, anim_cur = anim_hash = clip (the graph's
// current instance's first dword, its class hash; 0 without one), side_cur = side_left = side (graph int
// 0xbcb74ebf). Not ported: the base's cache pointer and message handler (0x119deb0), HeroMacroState vf+0x50(4),
// the actor component flag 0x35206b0(actor, 1), 0xf12750(actor, 0, 1, -1) and the mover's 0x3512ef0.
void ActivateRemote(WallRunRemote& r, uint32_t clip, uint32_t side);

// The engine side of the receiver 0x141fd10.
struct WallRunRemoteCalls {
  virtual void SetF21c(uint8_t v) = 0;   // 0x28a42c0(actor, 0xc21b590, 0): component u32 +0x48 = v
  virtual void Anim(WallRunRemote& r) = 0;  // 0x1420730(this): animation graph parameters, clip request and rate
  virtual bool HasVolume() = 0;          // 0x145e650(Driver_ActorPosition(this)) != 0
  virtual bool VolumeFacesWall() = 0;    // 0x145e5e0(vol)
  virtual void MoverMove(const Vec3& disp, const Vec3& facing) = 0;  // MoverStandard_Move([cache+0xf8], .., 1, 0)
};

// 0x141fd10 (HeroStateWallRunMove vf15, this, msg) for Motion's message: stores its fields (f1dc = -101, as
// Motion does not send 0x5becae87), normal and vel_dir through frame, the side unless negative, Anim, then moves
// the hero by disp with the message's facing, else TurnAway(vel_dir, normal) (-normal in a volume where
// 0x145e5e0 holds).
void Receive(WallRunRemote& r, const WallRunMessage& m, WallRunRemoteCalls& c);

// The engine side of the receiver's animation part 0x1420730 (graph = [cache+0x50]).
struct WallRunAnimCalls {
  virtual void Restart() = 0;                            // 0x28cb150(graph, 0)
  virtual void SetVar(uint32_t hash, float v) = 0;       // 0x28cebc0(graph, hash, v)
  virtual void SetVarInt(uint32_t hash, int32_t v) = 0;  // 0x28ceaf0(graph, hash, v)
  // MoverStandard [cache+0xf8] vf16 0x350f0e0(m, &v, 1), inlined: (+0x2d4 - +0x3c4 - +0x304) times 1 / +0x44c
  // (0 unless +0x44c > 0).
  virtual Vec3 MoverVelocity() = 0;
  virtual float StateDt() = 0;                           // 0x29ba820(this)
  // vol = 0x145e650(Driver_ActorPosition(this)); vol && 0x145ea30(vol, &c1, &c2, &max_rate, &lo, &hi).
  virtual bool VolumeSpring(float* c1, float* c2, float* max_rate, float* lo, float* hi) = 0;
  // 0x28c7080(graph, &h, anim, 0, -1, 0), then EntityRegistry_Lookup(h); false without the instance.
  virtual bool Request(uint32_t anim) = 0;
  virtual void SetInstanceFlag(uint32_t hash) = 0;       // 0x28db0d0(the requested instance, hash, 1)
  // 0x2a3eea0(list 0xbb51c20, 0xd6f66c29, actor id 0x29ba730(this), ...) with +0x138 = side, +0x08 / +0x18 |= 0x200.
  virtual void ClipMessage(uint8_t side) = 0;
  virtual float RootSpeed() = 0;                         // 0x28cc530(graph): layer 0's root speed
  virtual void SetRate(float rate) = 0;                  // 0x28ce590(graph, rate, 0)
};

// 0x1420730(this): the side variables (0x5a9c8ddf, 0xd2a5efb7), the turn variable 0x4c4ff823 (a spring on the
// yaw of vel_dir about the normal, as a fraction of the volume's or the -90..90 degree range, or the one-shot
// clip_phase), the clip request when the clip or the side changed (variable 0xbcb74ebf), and the clip rate:
// rate when > 0, else speed / root speed in 0.15..1.15 on the loop clip 0x3397cc6a, 1 on the others. The speed is
// the mover's unless f1dc >= -100.
void ReceiverAnim(WallRunRemote& r, WallRunAnimCalls& c);

}  // namespace msm2::wallrun
