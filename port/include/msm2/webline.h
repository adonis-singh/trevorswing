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
  uint8_t pad_124[0x34];
  uint64_t sway;  // +0x158 the sway block (SwayBlock)
  uint64_t sway_asset;  // +0x160 the sway block's asset, its type at +8
  uint8_t pad_168[0x18];
  uint8_t f180;  // +0x180 Hero vf+0x88: the swing line starts with 8 hand points
  uint8_t pad_181[0x2b];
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
  uint8_t pad_834[0x4];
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
  uint8_t pad_870[0x50];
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
  uint8_t pad_8d8[0x4];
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
  uint8_t pad_944[0x50];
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
  uint8_t pad_60[0x228];
  Vec3 web_start[11];  // +0x288 slot points (0xaad920)
  Vec3 gun_attach[11];  // +0x30c (0xaad440)
  Vec3 web_attach[11];  // +0x390 (0xaad3c0)
  Vec3 web_end[11];  // +0x414 (0xaad340)
  Vec3 up;  // +0x498
  Quat up_turn;  // +0x4a4 the rotation of up since last frame
  uint32_t up_source;  // +0x4b4
  uint32_t vel_source;  // +0x4b8 the component whose velocity the sway follows
  uint8_t pad_4bc[0x8];
  uint32_t stamp;  // +0x4c4 the frame the slots were refreshed
  uint8_t pad_4c8[0x48];
  Vec3 prev_slot[11];  // +0x510
  Vec3 slot_vel[11];  // +0x594
  uint64_t records;  // +0x618 HeroRope[16]
  uint8_t pad_620[0x10];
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
  virtual void Splat(RopeManager& m, Rope& r, float dt) = 0;  // 0xab39a0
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
  virtual bool StrandWidth() = 0;  // Hero vf+0x58 0x10e9990
  // Kill 0xaac940: the instances (0x2cf4620 on +0, +0x8dc, +4, +0xc, +8, +0x10; 0x28a8820 on +0x8e0), the sound
  // (0x29618e0), and Hero vf+0xa8 0x10eb5e0 on the record's strand instances.
  virtual void Release(Rope& r, HeroRope& rec) = 0;
  // The arrival sounds 0x2a3eea0 / 0x2a3f080, when the shot reaches the far end this frame.
  virtual void Arrived(const Rope& r) = 0;
  // After the polyline: the splat (+0x8dc) when flags bit 6, the shot sound, the +8 / +0xc instance transforms and
  // Hero vf+0x98 (strand visibility). Render and sound only.
  virtual void Effects(Rope& r) = 0;
};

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

static_assert(offsetof(RopeConfig, points) == 0x30);
static_assert(offsetof(RopeConfig, wave1_amp) == 0x48);
static_assert(offsetof(RopeConfig, wave2_amp) == 0x68);
static_assert(offsetof(RopeConfig, stretch) == 0x88);
static_assert(offsetof(RopeConfig, travel_slow) == 0xb0);
static_assert(offsetof(RopeConfig, ripple_from) == 0xe0);
static_assert(offsetof(RopeConfig, release_time) == 0x100);
static_assert(offsetof(RopeConfig, release_wave_freq) == 0x120);
static_assert(offsetof(RopeConfig, sway) == 0x158);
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
static_assert(offsetof(Rope, kind) == 0x8c0);
static_assert(offsetof(Rope, flags) == 0x8cc);
static_assert(offsetof(Rope, user) == 0x8d0);
static_assert(offsetof(Rope, far_end) == 0x8e4);
static_assert(offsetof(Rope, cap_normal) == 0x914);
static_assert(offsetof(Rope, captured) == 0x930);
static_assert(offsetof(Rope, rays) == 0x934);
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
static_assert(offsetof(RopeManager, web_start) == 0x288);
static_assert(offsetof(RopeManager, web_end) == 0x414);
static_assert(offsetof(RopeManager, up) == 0x498);
static_assert(offsetof(RopeManager, stamp) == 0x4c4);
static_assert(offsetof(RopeManager, prev_slot) == 0x510);
static_assert(offsetof(RopeManager, slot_vel) == 0x594);
static_assert(offsetof(RopeManager, records) == 0x618);
static_assert(sizeof(RopeManager) == 0x630);

}  // namespace msm2::webline
