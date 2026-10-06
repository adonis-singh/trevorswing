// MSM2 web lines: Hero::HeroRopeManager ([cache+0x2e8], vtable 0x5395950, base RopeManager 0x5395880) owns 16
// ropes of 0xa18 bytes; each frame the manager update (vf10 0x10e9550) runs the rope update 0xaafef0 on every live
// rope, which rebuilds the rope's polyline (+0x2c, count +0x83c) from the hand slot to the far end: the shot
// travelling out, the two travelling waves, the ripple when it lands, the sag and wave of a released rope, the sway
// spring, and the Hero overrides (the hand curve of a swing line, the noise and the three strands). RE notes:
// docs/re/webline.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::webline {

// Rope tuning, 0x1c8 bytes: HeroSwingConfig +0x280 / +0x448 / +0x610 / +0x9a0 by kind (Hero vf+0x80 0x10e99f0).
struct RopeConfig {
  uint8_t pad_0[0x30];
  int16_t points;  // +0x30 polyline points, at most 128
  uint8_t pad_32[0x2];
  float shape;  // +0x34 the point spacing exponent is Sat(shape) + 1
  float width;  // +0x38 Hero vf+0x90: rope +0x864 = width/2 + width/2 * amp
  float f3c;  // +0x3c copied to rope +0x870 at the acquire
  uint8_t pad_40[0x8];
  float wave1_amp;  // +0x48 along the frame's up row
  float wave1_len;  // +0x4c wavelength, 1/len per unit length (0: 0.5)
  float wave1_phase;  // +0x50 times pi
  float age_wave1;  // +0x54 before this age wave 1 moves at wave1_speed_early
  float wave1_speed_early;  // +0x58
  float wave1_speed;  // +0x5c
  uint8_t pad_60[0x8];
  float wave2_amp;  // +0x68 along the frame's side row
  float wave2_len;  // +0x6c
  float wave2_phase;  // +0x70 times pi, minus pi/2
  float age_wave2;  // +0x74
  float wave2_speed_early;  // +0x78
  float wave2_speed;  // +0x7c
  uint8_t pad_80[0x8];
  float stretch;  // +0x88 above 1: the wavelength grows by up to this factor ...
  float stretch_from;  // +0x8c ... between these lengths along the rope
  float stretch_to;  // +0x90
  float amp_len;  // +0x94 above 1e-4: the waves scale with Sat(rope length / amp_len)
  float window[4];  // +0x98 the wave window along the rope (0xaad260), each (w + 1) / 2
  uint8_t pad_a8[0x8];
  float travel_slow;  // +0xb0 the shot's speed (lengths per second) blends from this ...
  float travel_fast;  // +0xb4 ... to this ...
  float travel_from;  // +0xb8 ... between these ages ...
  float travel_to;  // +0xbc
  float travel_exp;  // +0xc0 ... with exponent travel_exp + 1
  float amp_start;  // +0xc4 the wave amplitude rises from this to 1 until min(amp_rise, amp_rise2, amp_end) ...
  float amp_rise;  // +0xc8
  float amp_rise2;  // +0xcc
  float amp_end;  // +0xd0 ... and falls to 0 at amp_end
  float amp_decay;  // +0xd4 max(., 1): the wavelength scale while it falls
  uint8_t pad_d8[0x8];
  float ripple_from;  // +0xe0 the landing ripple fades over [min(ripple_from, ripple_len), ripple_len] after amp_end
  float ripple_len;  // +0xe4
  float ripple_freq;  // +0xe8
  float ripple_amp;  // +0xec
  float ripple_k;  // +0xf0 ripple wavenumber, per rope length
  uint8_t pad_f4[0xc];
  float release_time;  // +0x100 a released rope dies after this
  float gravity;  // +0x104 a released rope's near end falls at this per second ...
  float sag;  // +0x108 ... and its middle sags by this
  float release_amp_from;  // +0x10c a released rope's wave rises over [from, max(to, from + 0.25)]
  float release_amp_to;  // +0x110
  float release_blend;  // +0x114 the near end follows the hand for this long after the release
  float release_wave_len;  // +0x118
  float release_wave_amp;  // +0x11c
  float release_wave_freq;  // +0x120
  uint8_t release_kills;  // +0x124 0xaae910: a release kills the rope at once
  uint8_t pad_125[0xb];
  float copied[9];  // +0x130 .. +0x150 copied to rope +0x87c .. +0x89c at the create
  uint8_t pad_154[0x4];
  uint64_t sway;  // +0x158 the sway block (SwayBlock)
  uint64_t sway_asset;  // +0x160 the sway block's asset, its type at +8
  float splat_min;  // +0x168 impact spread random range (0xab39a0)
  float splat_max;  // +0x16c
  float splat_leg_width;  // +0x170 leg joint scale (0x99edb0)
  uint8_t splat_on;  // +0x174 the create makes the splat instance (with the manager's splat asset)
  uint8_t f175;  // +0x175 copied to rope +0x932
  uint8_t splat_follow;  // +0x176 align the cone to the rope when f175 is set (0xab3520)
  uint8_t splat_entity_forward;  // +0x177 align to the negative entity forward (0xab39a0)
  float splat_length_min;  // +0x178
  float splat_length_max;  // +0x17c
  uint8_t f180;  // +0x180 Hero vf+0x88: the swing line starts with 8 hand points
  uint8_t pad_181[0x17];
  int32_t dissolve;  // +0x198 negative: the release plays the 'rope dissolve' sound (asset +0x188)
  uint8_t pad_19c[0xc];
  uint8_t strands;  // +0x1a8 Hero vf+0x70: the rope gets the three strand instances
  uint8_t pad_1a9[0x3];
  float strand_width;  // +0x1ac
  uint8_t pad_1b0[0x4];
  float strand_amp;  // +0x1b4
  float strand_from;  // +0x1b8
  float strand_to;  // +0x1bc
  float strand_c0;  // +0x1c0
  float strand_c4;  // +0x1c4
};

// The sway spring's tuning block (0xaabbf0 reads +0x8 .. +0x38).
struct SwayBlock {
  uint8_t pad_0[0x8];
  float f[13];  // +0x08 .. +0x38
};

struct Rope {  // 0xa18 bytes
  uint32_t inst[5];  // +0x00 render instances: tube, +4, +8 and +0x10 effects, +0xc
  uint8_t pad_14[0x4];
  uint64_t cfg;  // +0x18 RopeConfig
  uint64_t sound;  // +0x20
  uint8_t pad_28[0x4];
  Vec3 pts[128];  // +0x2c the polyline, count +0x83c
  Vec3 hand[8];  // +0x62c Hero vf+0x88: the swing line's hand points, as offsets
  Vec3 fixed[32];  // +0x68c a fixed path (count +0x840) between the near and far ends
  Vec3 far_local;  // +0x80c the target: world point, or local to far_entity
  Vec3 far_world;  // +0x818 the far end this frame (0xab52f0)
  Vec3 frame_dir;  // +0x824 the wave frame's forward, rotated with the manager's up each frame
  uint32_t far_entity;  // +0x830 handle, 0 for a world point
  uint32_t f834;  // +0x834
  uint32_t far_joint;  // +0x838
  int32_t count;  // +0x83c
  uint32_t fixed_count;  // +0x840
  uint8_t pad_844[0x4];
  float age;  // +0x848
  float released;  // +0x84c time since the release
  float travel;  // +0x850 0..1, how far the shot has gone
  float delay;  // +0x854
  float amp;  // +0x858 wave amplitude this frame
  float phase1;  // +0x85c
  float phase2;  // +0x860
  float width;  // +0x864
  float amp_hold;  // +0x868 the amplitude after amp_end
  float wave_scale;  // +0x86c
  float f870;  // +0x870 config +0x3c
  uint8_t pad_874[0x4];
  int32_t f878;  // +0x878 3 at the create
  float copied[9];  // +0x87c .. +0x89c config +0x130 .. +0x150
  uint32_t f8a0;  // +0x8a0 the manager block's +0xa0
  uint8_t pad_8a4[0x4];
  uint64_t block[3];  // +0x8a8 the manager's render block (+0x88, or +0x130 with the suit flag), +0x40, +0x60
  int32_t kind;  // +0x8c0 2 swing, 3 zip / point, 4, 5, 6, 7
  int32_t slot;  // +0x8c4 hand slot (0 left, 1 right), 0..10
  uint16_t index;  // +0x8c8 the hero record index
  uint16_t gen;  // +0x8ca handle generation
  uint8_t flags;  // +0x8cc 1 live, 2 released, 4 capture at release, 8 travelling, 0x10, 0x20 retracting,
                  // 0x40 just shot, 0x80 parent spline
  uint8_t flags2;  // +0x8cd
  uint8_t pad_8ce[0x2];
  uint32_t user;  // +0x8d0 acquire flags
  uint32_t entity;  // +0x8d4 the captured entity
  uint32_t f8d8;  // +0x8d8
  uint32_t splat;  // +0x8dc splat instance
  uint32_t f8e0;  // +0x8e0
  Vec3 far_end;  // +0x8e4 the far end the polyline ends at
  Vec3 cap_local;  // +0x8f0 captured point, entity space
  Vec3 cap_world;  // +0x8fc captured point
  Vec3 cap_nlocal;  // +0x908 captured normal, entity space
  Vec3 cap_normal;  // +0x914
  float splat_rand;  // +0x920
  float splat_size;  // +0x924
  int32_t cap_joint;  // +0x928
  uint32_t f92c;  // +0x92c
  uint8_t captured;  // +0x930
  uint8_t splat_state;  // +0x931 0xab39a0: 2 sweep, 3 result, 4 rays, 5, 6 settled
  uint8_t f932;  // +0x932
  uint8_t pad_933[0x1];
  uint32_t rays[4];  // +0x934
  int32_t f944[4];  // +0x944 -1 with a splat instance
  Vec3 leg_local[4];  // +0x954 hit local to the captured entity joint (0xab39a0 states 4/6)
  uint32_t f984;  // +0x984 acquire argument
  float f988;  // +0x988 the width at the create
  float f98c;  // +0x98c -1 at the create
  float f990;  // +0x990
  float timer_c;  // +0x994 the +0xc effect's timer
  float dur8;  // +0x998
  float timer8;  // +0x99c the +0x8 effect's timer
  float dur10;  // +0x9a0
  float timer10;  // +0x9a4 the +0x10 effect's timer
  uint32_t effect_index;  // +0x9a8 the +0x10 effect's point index
  Vec3 effect_point;  // +0x9ac
  uint8_t effect_pin;  // +0x9b8 store the +0x10 effect's point
  uint8_t pad_9b9[0x3];
  Vec3 sway;  // +0x9bc sway offset of the middle of the rope
  Vec3 sway_vel;  // +0x9c8
  Vec3 prev_near;  // +0x9d4 the near end (pts[first - 1]) last frame
  Vec3 prev_far;  // +0x9e0
  float sway_k;  // +0x9ec above 0: the sway block's +0x34
  float sway_damp;  // +0x9f0 above 0: the sway block's +0x38
  uint8_t sway_far;  // +0x9f4 the sway follows the far end's motion too
  uint8_t pad_9f5[0x3];
  uint32_t cb;  // +0x9f8
  uint8_t pad_9fc[0x4];
  uint64_t cb_a00;  // +0xa00
  uint64_t cb_a08;  // +0xa08
  int32_t fa10;  // +0xa10
  uint32_t fa14;  // +0xa14
};

struct HeroRope {  // 0x1228 bytes, [manager +0x618] + rope.index * 0x1228
  int32_t slot2;  // +0x00 Hero vf+0x88: the other hand's slot, -1 without
  float grab;  // +0x04 0..1, the hand curve's progress
  float grab_rate;  // +0x08
  uint32_t strand_inst[3];  // +0x0c
  int32_t strand_count[3];  // +0x18
  Vec3 strand[3][128];  // +0x24
  uint8_t strands_on;  // +0x1224
  uint8_t pad_1225[0x3];
};

struct RopeManager {  // Hero::HeroRopeManager, 0x630 bytes
  uint8_t pad_0[0x10];
  uint64_t owner;  // +0x10 pointer to the owner entity pointer
  uint8_t pad_18[0x38];
  uint64_t ropes;  // +0x50 Rope[count]
  uint32_t rope_count;  // +0x58
  int32_t live;  // +0x5c
  uint8_t pad_60[0x28];
  uint8_t render_block[2][0xa8];  // +0x88, +0x130 with the suit flag: the ropes' render data (+0xa0 copied)
  uint32_t joints[4][11];  // +0x1d8 the slot arrays' joint hashes (0xaab480)
  Vec3 web_start[11];  // +0x288 slot points (0xaad920)
  Vec3 gun_attach[11];  // +0x30c (0xaad440)
  Vec3 web_attach[11];  // +0x390 (0xaad3c0)
  Vec3 web_end[11];  // +0x414 (0xaad340)
  Vec3 up;  // +0x498
  Quat up_turn;  // +0x4a4 the rotation of up since last frame
  uint32_t up_source;  // +0x4b4
  uint32_t vel_source;  // +0x4b8 the component whose velocity the sway follows
  uint32_t release_handle;  // +0x4bc released when release_timer runs out
  float release_timer;  // +0x4c0
  uint32_t stamp;  // +0x4c4 the frame the slots were refreshed
  // Asset references, loaded when negative (bit 63); [1] with the suit flag when it is loaded, else [0].
  int64_t splat_asset[2];  // +0x4c8 the splat model (create, with config splat_on)
  int64_t splat_material;  // +0x4d8
  int64_t material[2];  // +0x4e0 the tube's material
  int64_t cap_asset;  // +0x4f0 the +4 instance
  int64_t sound_asset;  // +0x4f8
  uint8_t pad_500[0x4];
  uint8_t flags;  // +0x504 1 the suit flag at the last create, 2 refresh the slots without live ropes
  uint8_t pad_505[0x3];
  uint64_t hero;  // +0x508
  Vec3 prev_slot[11];  // +0x510
  Vec3 slot_vel[11];  // +0x594
  uint64_t records;  // +0x618 HeroRope[16]
  uint32_t delayed[2];  // +0x620 released together when delay_timer runs out
  float delay_timer;  // +0x628
  uint8_t pad_62c[0x4];
};

// An entity handle resolved by 0x28a8970: whether the handle's slot holds an entity, the entity's +0x5f and its
// world matrix over its scales (0x60df50).
struct EntityRef {
  bool present;
  uint8_t kind;
  Mat4 world;
  Vec3 pos;  // 0x378800: entity +0x30, or -1048576 on all axes without an entity
};

// The engine side of the rope update.
struct RopeCalls {
  virtual const RopeConfig& Config(uint64_t cfg) = 0;
  virtual HeroRope& Record(const RopeManager& m, uint16_t index) = 0;
  virtual uint32_t FrameClock() = 0;  // u32 0xc10e6f4
  virtual void RefreshSlots(RopeManager& m) = 0;  // Hero vf+0xb0 0x10eb680
  virtual uint8_t OwnerKind() = 0;  // [[m+0x10]] +0x5f, 0 without an owner
  virtual bool Entity(uint32_t handle, EntityRef* e) = 0;  // 0x28a8970, false when the handle resolves to nothing
  // A joint of a kind-0 entity's object (the far end on a joint, 0xaad4c0): its model matrix, the locator
  // (Anim_JointMatrix 0x2b15fe0) when 0x2b16f60 finds it, else the skeleton joint (0x2b15dc0) when 0x2b16f20 does,
  // and the object's matrix as stored (Mat4_Mul's b); false without either.
  virtual bool EntityJoint(uint32_t handle, uint32_t joint, Mat4* model, Mat4* object) = 0;
  virtual void Splat(RopeManager& m, Rope& r, float dt) = 0;  // 0xab39a0
  // 0xaaea70 before its rope update 0xaafef0: a kind-7 rope's tracking (TrackEventRope, msm2/webline_cone.h).
  virtual void EventRope(RopeManager& m, Rope& r) = 0;
  virtual bool Instance(uint32_t handle) = 0;  // 0x2cf6280 / 0x2cf61a0
  // The +0x10 effect along the rope (render): with effect_pin set, its point and index into effect_point and
  // effect_index.
  virtual void PlaceEffect(Rope& r) = 0;
  virtual bool Velocity(Vec3* v) = 0;  // 0x29bd7b0(m+0x4b8), 0x3534250
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(m)
  virtual bool SwayOn() = 0;  // u8 0x9939db0
  virtual const SwayBlock* SwayGlobal() = 0;  // [0xae8ae28]
  virtual const SwayBlock& SwayDefault() = 0;  // 0xae8ae40
  virtual bool SwayAssetType(const RopeConfig& c, uint32_t* type) = 0;  // [[c+0x160]+8], false when [c+0x160] is 0
  virtual const SwayBlock& SwayAsset(const RopeConfig& c) = 0;  // [c+0x158]
  // Hero vf+0x58 0x10e9990: the suit flag (hero +0x508 state 0x42e14ae8 with its byte +0x24dd bit 4).
  virtual bool SuitFlag() = 0;
  virtual bool ForceStrands() = 0;  // u8 0xb223090, with the suit flag: the create's strand instances
  virtual uint64_t KindConfig(int32_t kind) = 0;  // Hero vf+0x80 0x10e99f0: the kind's RopeConfig, 0 without
  // The create's instances (render): the tube 0x2ce63b0 (+0), the cap 0xaabaf0 / 0x2ce7ab0 (+4), the splat
  // 0x2ce6290 (+0x8dc), the sound entity 0x28a7760 / 0x2ce5240 (+0x8e0, 0 without the asset), and Hero vf+0x70's
  // strand instances (record +0xc .. +0x14).
  virtual uint32_t TubeInstance(const RopeManager& m) = 0;
  virtual uint32_t CapInstance(const RopeManager& m) = 0;
  virtual uint32_t SplatInstance(const RopeManager& m, int64_t asset) = 0;
  virtual uint32_t SoundEntity(const RopeManager& m) = 0;
  virtual uint32_t StrandInstance(const RopeManager& m) = 0;
  // The splat model's joint 0x5a9bd765 (0x2b15dc0) translation; false without the instance's object.
  virtual bool SplatJoint(uint32_t splat, Vec3* t) = 0;
  virtual void Fade(uint32_t inst, float t) = 0;  // 0x2ddaad0 on the instance's object, when it has one
  virtual uint64_t DissolveSound(const RopeConfig& c) = 0;  // 0x2aec170(.., 0x3098730(c+0x188), 0, "rope dissolve")
  virtual bool UpSource(Vec3* up) = 0;  // 0x29bd7b0(m+0x4b4) +0x2ec, false without the object
  virtual void Callback(RopeManager& m, Rope& r) = 0;  // [r+0xa00](object of r+0x9f8 + [r+0xa08], r, m)
  // After the ropes: the render submission 0xaaca50 and the audio priority pass (vf+0xc0, 0x28a6300).
  virtual void Submit(RopeManager& m) = 0;
  // Kill 0xaac940: the instances (0x2cf4620 on +0, +0x8dc, +4, +0xc, +8, +0x10; 0x28a8820 on +0x8e0), the sound
  // (0x29618e0), and Hero vf+0xa8 0x10eb5e0 on the record's strand instances.
  virtual void FreeInstances(Rope& r, HeroRope& rec) = 0;
  // The arrival sounds 0x2a3eea0 / 0x2a3f080, when the shot reaches the far end this frame.
  virtual void Arrived(const Rope& r) = 0;
  // After the polyline: the splat (+0x8dc) when flags bit 6, the shot sound, the +8 / +0xc instance transforms and
  // Hero vf+0x98 (strand visibility). Render and sound only.
  virtual void Effects(Rope& r) = 0;
};

// The rope of a handle (index | generation << 16): live, generation equal and not 0; null otherwise.
Rope* Lookup(RopeManager& m, uint32_t handle);
// 0xaabd20(m, kind, slot, cfg): a free rope (kind 0), else the released one released longest; 0 when none is free or
// without a config (cfg 0: Hero vf+0x80(kind)).
uint32_t Create(RopeManager& m, int32_t kind, int32_t slot, uint64_t cfg, RopeCalls& c);
// 0xaac7a0(m, &handle, kind, slot, cfg, user, f984): keeps a valid handle, else creates and shoots the rope.
bool Acquire(RopeManager& m, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984,
             RopeCalls& c);
// 0xab5290(m, handle, entity, &p, local) / 0xab2800: the far end on an entity, p moved into the entity's frame
// unless local.
void SetFarEntity(RopeManager& m, uint32_t handle, uint32_t entity, const Vec3& p, bool local, RopeCalls& c);
void SetFarPoint(RopeManager& m, uint32_t handle, const Vec3& p);  // 0xab51d0
void SetFarJoint(RopeManager& m, uint32_t handle, uint32_t entity, uint32_t joint);  // 0xab5230
// HeroRopeAttachEvent (0xe6c77d1f) and HeroRopeReleaseEvent (0x9fe82ed8), the handlers the manager's init 0xaaa5a0
// registers for the hero's clip events: 0xaae010(m, ev) releases the hand's kind-7 rope (event +0x150 AttachHand, -1
// any) and creates a new one (kind 7, slot = the hand, cfg = the event's HeroRopeConfig asset or 0) with delay = event
// +0x154 AutoReleaseTime (-1 none); 0xaae380(m, ev) releases the hand's (event +0x138). cfg: the asset 0xaae010
// resolves from event +0x138 / +0x144 (0 without one).
void RopeAttachEvent(RopeManager& m, int32_t hand, float autoRelease, uint64_t cfg, RopeCalls& c);
void RopeReleaseEvent(RopeManager& m, int32_t hand, RopeCalls& c);
// 0xab5170(m, handle, slot) with Hero vf+0x78 0x10eb640 (the hand curve's other hand follows).
void SetSlot(RopeManager& m, uint32_t handle, int32_t slot, RopeCalls& c);
// 0xaae910(m, r, now): fade the effects, then kill, retract or release.
void Release(RopeManager& m, Rope& r, bool now, RopeCalls& c);
// 0xab25e0(m, &handle, now, keep): Release on a valid handle; the handle is cleared unless keep.
void ReleaseHandle(RopeManager& m, uint32_t* handle, bool now, bool keep, RopeCalls& c);
// 0xab2710(m, &handle, t): release the handle when t runs out (UpdateManager); the handle is kept.
void ReleaseAfter(RopeManager& m, const uint32_t* handle, float t);
// Hero 0x10ebd00(m, handle): the hand curve follows one hand (record slot2 -1).
void SingleHand(RopeManager& m, uint32_t handle, RopeCalls& c);
// Hero 0x10ebae0(m, handle): the other hand joins the hand curve (slot2 = 1 for slot 0, 0 for slot 1).
void TwoHands(RopeManager& m, uint32_t handle, RopeCalls& c);
// Hero 0x10ebb40(m, handle, t): the hand curve's grab takes t seconds (grab_rate 1/t, 100000 below 1e-4 or NaN).
void SetGrabTime(RopeManager& m, uint32_t handle, float t, RopeCalls& c);
// Hero 0x10ebbc0(m, h0, h1, t): release h0 and h1 together after min(t, 2) s (UpdateManager), releasing the
// previously delayed handles that are neither.
void DelayRelease(RopeManager& m, uint32_t h0, uint32_t h1, float t, RopeCalls& c);
// Hero 0x10ebec0(m): ReleaseHandle on both delayed handles now; delayed cleared, delay_timer -1.
void ReleaseDelayed(RopeManager& m, RopeCalls& c);
// Hero 0x10ebfb0(m, &h0, &h1): the delayed handles move to the caller, no longer released; delay_timer -1.
void TakeDelayed(RopeManager& m, uint32_t* h0, uint32_t* h1);
// Hero vf10 0x10e9550(m, dt) with the base vf10 0xaaad00: slots, up, every rope, the delayed release, slot velocities.
void UpdateManager(RopeManager& m, float dt, RopeCalls& c);
// 0xaafef0(m, r, dt).
void UpdateRope(RopeManager& m, Rope& r, float dt, RopeCalls& c);
// 0xaad4c0(r, &out): the far end in world space.
Vec3 FarEnd(const Rope& r, RopeCalls& c);
// 0xab52f0(r): the captured point and normal from the captured entity, then far_world = FarEnd.
void CaptureFrame(Rope& r, RopeCalls& c);
// 0xaac940(m, r).
void KillRope(RopeManager& m, Rope& r, RopeCalls& c);
// 0xaaf1f0(m, r, dt, &near, first, amp): the sway spring of the rope's middle.
void Sway(RopeManager& m, Rope& r, float dt, const Vec3& near, int first, RopeCalls& c);
// Len with the products v*s instead of s*v (inline in 0xaaf1f0 and 0x10ea3f0).
float LenVS(const Vec3& v);
// The slot readers 0xaad920 (web_start) / 0xaad440 (gun_attach) / 0xaad3c0 (web_attach): refresh the slot points
// when stale, then the slot's point (0 past slot 10).
Vec3 Slot(RopeManager& m, const Vec3 (&arr)[11], int32_t slot, RopeCalls& c);
// 0xaad260(m, x, a, b, in, out): the window over [a, b], rising over the first `in` and falling over the last `out`.
float Window(float x, float a, float b, float in, float out);
// Hero vf+0x88 0x10e9af0(m, r, dt, &first): the swing line's hand points.
void HandCurve(RopeManager& m, Rope& r, float dt, int* first, RopeCalls& c);
// Hero vf+0x90 0x10ea3f0(m, r, first, &up, &side): the width, the noise and the three strands.
void Strands(RopeManager& m, Rope& r, int first, const Vec3& up, const Vec3& side, RopeCalls& c);

// A hero state's calls on the hero's rope manager [cache+0x2e8] and the two lookups they make (the zip vf27, the
// slingshot 0x1310fa0, the ledge crest 0x1216670, the jumps 0x12dddb0).
struct StateLineCalls {
  virtual bool Entity(uint32_t handle) = 0;  // 0x28a8970(&handle) != 0
  // 0x3093c20(0x9f0c528, ref): the loaded asset's entry; its +0x30 when the entry is of kind 4 and +0x30 is a
  // HeroRopeConfig (its vf+8 type id is [0x9c3fef8]'s +8, else its vf+0x40), else 0.
  virtual uint64_t RopeAsset(uint64_t ref) = 0;
  virtual bool Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
                       uint32_t f984) = 0;                                             // 0xaac7a0
  virtual void FarJoint(uint32_t handle, uint32_t entity, uint32_t joint) = 0;       // 0xab5230
  virtual void FarEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local) = 0;  // 0xab5290
  virtual void FarPoint(uint32_t handle, const Vec3& p) = 0;                         // 0xab51d0
  virtual void Release(uint32_t* handle) = 0;                       // 0xab25e0(m, &handle, 0, 0)
  virtual void DropTogether(uint32_t h0, uint32_t h1, float t) = 0;  // Hero 0x10ebbc0
  virtual void TakeDelayed(uint32_t* h0, uint32_t* h1) = 0;          // Hero 0x10ebfb0
  virtual void ReleaseDelayed() = 0;                                 // Hero 0x10ebec0
};

static_assert(offsetof(RopeConfig, points) == 0x30);
static_assert(offsetof(RopeConfig, wave1_amp) == 0x48);
static_assert(offsetof(RopeConfig, wave2_amp) == 0x68);
static_assert(offsetof(RopeConfig, stretch) == 0x88);
static_assert(offsetof(RopeConfig, travel_slow) == 0xb0);
static_assert(offsetof(RopeConfig, ripple_from) == 0xe0);
static_assert(offsetof(RopeConfig, release_time) == 0x100);
static_assert(offsetof(RopeConfig, release_wave_freq) == 0x120);
static_assert(offsetof(RopeConfig, release_kills) == 0x124);
static_assert(offsetof(RopeConfig, copied) == 0x130);
static_assert(offsetof(RopeConfig, sway) == 0x158);
static_assert(offsetof(RopeConfig, splat_on) == 0x174);
static_assert(offsetof(RopeConfig, dissolve) == 0x198);
static_assert(offsetof(RopeConfig, strands) == 0x1a8);
static_assert(offsetof(RopeConfig, f180) == 0x180);
static_assert(offsetof(RopeConfig, strand_width) == 0x1ac);
static_assert(sizeof(RopeConfig) == 0x1c8);
static_assert(sizeof(SwayBlock) == 0x3c);
static_assert(offsetof(Rope, cfg) == 0x18);
static_assert(offsetof(Rope, pts) == 0x2c);
static_assert(offsetof(Rope, hand) == 0x62c);
static_assert(offsetof(Rope, fixed) == 0x68c);
static_assert(offsetof(Rope, far_local) == 0x80c);
static_assert(offsetof(Rope, frame_dir) == 0x824);
static_assert(offsetof(Rope, count) == 0x83c);
static_assert(offsetof(Rope, age) == 0x848);
static_assert(offsetof(Rope, wave_scale) == 0x86c);
static_assert(offsetof(Rope, copied) == 0x87c);
static_assert(offsetof(Rope, block) == 0x8a8);
static_assert(offsetof(Rope, kind) == 0x8c0);
static_assert(offsetof(Rope, flags) == 0x8cc);
static_assert(offsetof(Rope, user) == 0x8d0);
static_assert(offsetof(Rope, far_end) == 0x8e4);
static_assert(offsetof(Rope, cap_normal) == 0x914);
static_assert(offsetof(Rope, captured) == 0x930);
static_assert(offsetof(Rope, rays) == 0x934);
static_assert(offsetof(Rope, f944) == 0x944);
static_assert(offsetof(Rope, f984) == 0x984);
static_assert(offsetof(Rope, timer_c) == 0x994);
static_assert(offsetof(Rope, timer8) == 0x99c);
static_assert(offsetof(Rope, timer10) == 0x9a4);
static_assert(offsetof(Rope, sway) == 0x9bc);
static_assert(offsetof(Rope, prev_far) == 0x9e0);
static_assert(offsetof(Rope, sway_far) == 0x9f4);
static_assert(offsetof(Rope, fa10) == 0xa10);
static_assert(sizeof(Rope) == 0xa18);
static_assert(offsetof(HeroRope, strand) == 0x24);
static_assert(offsetof(HeroRope, strands_on) == 0x1224);
static_assert(sizeof(HeroRope) == 0x1228);
static_assert(offsetof(RopeManager, ropes) == 0x50);
static_assert(offsetof(RopeManager, render_block) == 0x88);
static_assert(offsetof(RopeManager, joints) == 0x1d8);
static_assert(offsetof(RopeManager, web_start) == 0x288);
static_assert(offsetof(RopeManager, web_end) == 0x414);
static_assert(offsetof(RopeManager, up) == 0x498);
static_assert(offsetof(RopeManager, release_handle) == 0x4bc);
static_assert(offsetof(RopeManager, stamp) == 0x4c4);
static_assert(offsetof(RopeManager, splat_asset) == 0x4c8);
static_assert(offsetof(RopeManager, cap_asset) == 0x4f0);
static_assert(offsetof(RopeManager, flags) == 0x504);
static_assert(offsetof(RopeManager, hero) == 0x508);
static_assert(offsetof(RopeManager, delayed) == 0x620);
static_assert(offsetof(RopeManager, prev_slot) == 0x510);
static_assert(offsetof(RopeManager, slot_vel) == 0x594);
static_assert(offsetof(RopeManager, records) == 0x618);
static_assert(sizeof(RopeManager) == 0x630);

}  // namespace msm2::webline
