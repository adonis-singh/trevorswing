// MSM2 web-zip targeting (HeroTraversalTargeting, the part used by the air web zip). RE notes:
// docs/re/webzip.md section 3. Offsets are from the targeting object; mirrored ranges load from recorded dumps.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/zip_coll.h"

namespace msm2::zip {

// Targeting +0x40..+0x264: the per-frame context snapshot written by 0x11414b0.
struct TargetingCtx {
  uint8_t u40[0x54 - 0x40];
  Mat4 hero;              // +0x54 hero world matrix (+0x84 position)
  Mat4 cam;               // +0x94 camera world matrix (+0xb4 forward row)
  uint8_t ud4[0x138 - 0xd4];
  Vec3 cam_fwd_xz;        // +0x138
  float fov_deg;          // +0x144
  Vec3 vel;               // +0x148
  Vec3 vel_dir;           // +0x154
  Vec3 vel_dir_xz;        // +0x160
  Vec3 vel_side;          // +0x16c
  float speed, speed_xz;  // +0x178, +0x17c
  float elev_deg;         // +0x180
  Vec3 stick_dir;         // +0x184
  Vec3 stick2, stick3;    // +0x190, +0x19c
  Vec3 aim;               // +0x1a8
  Vec3 side, side2, side3;  // +0x1b4, +0x1c0, +0x1cc
  float stick_mag;        // +0x1d8
  Vec3 swing_attach;      // +0x1dc swing attach point A (world)
  Vec3 swing_tan;         // +0x1e8 swing arc tangent
  float swing_floor;      // +0x1f4 swing floor height
  float gravity, gravity_target;  // +0x1f8, +0x1fc jump driver gravity
  uint8_t u200[0x214 - 0x200];
  Vec3 plane_n;           // +0x214 (wall normal when f235, 0x11414b0)
  uint8_t u220[0x234 - 0x220];
  uint8_t f234, f235, f236, f237, f238, f239, f23a, f23b, f23c, f23d, f23e, f23f;
  uint8_t f240, f241, f242, f243, f244, f245, f246, f247;
  uint8_t u248[0x25c - 0x248];
  uint32_t skip_id;       // +0x25c entity the perch gather 0x11429c0 skips (packed handle), see SkipTarget
  float skip_time;        // +0x260 seconds left, -1 when none
  uint32_t fan[6][6];     // +0x264 collision handles of the web-zip fan: [row][pair*2 + side]
  uint32_t probe_ray;     // +0x2f4 forward ray
  uint32_t probe_sweep;   // +0x2f8 forward sweep
  uint32_t u2fc;
};
static_assert(offsetof(TargetingCtx, hero) == 0x54 - 0x40 && offsetof(TargetingCtx, cam) == 0x94 - 0x40 &&
              offsetof(TargetingCtx, cam_fwd_xz) == 0x138 - 0x40 && offsetof(TargetingCtx, vel) == 0x148 - 0x40 &&
              offsetof(TargetingCtx, stick_dir) == 0x184 - 0x40 && offsetof(TargetingCtx, aim) == 0x1a8 - 0x40 &&
              offsetof(TargetingCtx, side) == 0x1b4 - 0x40 && offsetof(TargetingCtx, stick_mag) == 0x1d8 - 0x40 &&
              offsetof(TargetingCtx, swing_floor) == 0x1f4 - 0x40 && offsetof(TargetingCtx, plane_n) == 0x214 - 0x40 &&
              offsetof(TargetingCtx, f234) == 0x234 - 0x40 && offsetof(TargetingCtx, f246) == 0x246 - 0x40 &&
              offsetof(TargetingCtx, skip_id) == 0x25c - 0x40 &&
              offsetof(TargetingCtx, fan) == 0x264 - 0x40 && offsetof(TargetingCtx, probe_ray) == 0x2f4 - 0x40 &&
              sizeof(TargetingCtx) == 0x300 - 0x40);

// Target entry (0x130): the web-zip fallback entry at targeting +0x14a30; the same layout is used by the
// zip point list at +0x13410.
struct ZipEntry {
  uint32_t type;          // +0x00 (0x12 for a zip-to-perch entry, 0 for the fan result)
  uint8_t u04[0x8c - 0x04];
  uint32_t zp_h[2];       // +0x8c zip point handle
  float zp_t;             // +0x94 zip point parameter
  uint8_t u98[4];
  uint32_t u9c;           // +0x9c
  uint8_t ua0[0xbc - 0xa0];
  uint32_t id_l, id_r;    // +0xbc, +0xc0 hit entity ids
  Vec3 target;            // +0xc4 aim point (hero position + aim * 100)
  uint8_t ud0[0xdc - 0xd0];
  Vec3 normal;            // +0xdc (-aim)
  uint8_t ue8[0xf4 - 0xe8];
  Vec3 left, right;       // +0xf4, +0x100 attach points
  uint8_t u10c[0x120 - 0x10c];
  uint8_t has_l, has_r;   // +0x120, +0x121
  uint8_t u122;
  uint8_t valid;          // +0x123
  uint8_t u124[0x130 - 0x124];
};
static_assert(offsetof(ZipEntry, id_l) == 0xbc && offsetof(ZipEntry, target) == 0xc4 &&
              offsetof(ZipEntry, normal) == 0xdc && offsetof(ZipEntry, left) == 0xf4 &&
              offsetof(ZipEntry, has_l) == 0x120 && offsetof(ZipEntry, valid) == 0x123 && sizeof(ZipEntry) == 0x130);

// Targeting +0x15020..+0x15044.
struct TargetingFlags {
  uint32_t perch_handle;  // +0x15020
  uint8_t u04[0x12 - 0x04];
  uint8_t fan_pending;    // +0x15032 fan issued, results not read yet
  uint8_t fan_mode;       // +0x15033 +0x246 at issue time
  uint8_t u14[0x1f - 0x14];
  uint8_t f1503f;         // +0x1503f
  uint8_t u20;
  uint8_t zip_comp;       // +0x15041 perch entity has the zip point component
  uint8_t u22, u23;
};
static_assert(offsetof(TargetingFlags, fan_pending) == 0x12 && offsetof(TargetingFlags, f1503f) == 0x1f &&
              offsetof(TargetingFlags, zip_comp) == 0x21 && sizeof(TargetingFlags) == 0x24);


// World queries read by the fallback target: results of the queries issued by the fan, in the order the
// original reads them.
struct FanQueries {
  // 0x2beea10: result of the query whose handle is at `handle` (0..35 fan[row][col], 36 probe_ray,
  // 37 probe_sweep); nullptr when the query has no hit. Consumes the handle.
  virtual const HitRecord* Result(int handle) = 0;
  // 0x2bf17e0: entity id of a hit (0 when none or excluded).
  virtual uint32_t HitId(const HitRecord& h) = 0;
  // 0x307ec20 on the global state .data 0xc149df8: the hand draws of 0x114d3c0 and 0x114e8b0.
  virtual uint32_t SideRandom() = 0;
  // 0x307ec20 for 0x114e8b0's draw above 15 deg between both columns' points ((r >> 15) & 1 clear) and one.
  virtual uint32_t PairRandom() = 0;
};

// Zip point on the hero's perch entity (+0x246 mode): its attach points and orientation.
struct PerchTarget {
  uint8_t has_r, has_l;
  Vec3 right, left;
  uint32_t id_r, id_l;
  Vec3 fwd;               // row 2 of the perch entity's world matrix (0x3967b0)
  uint32_t h14acc, perch_handle;  // 0x29ba730 handles of the zip point and the perch component
};

// World queries made by the fan.
struct FanWorld {
  virtual uint32_t Ray(const Vec3& from, const Vec3& to) = 0;                  // 0x2c006d0 -> handle
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;  // 0x2c00900 -> handle
  // 0x14146c570: closest registered zip object point inside a cone of `deg` around dir within len.
  virtual bool ConeTarget(const Vec3& origin, const Vec3& dir, float len, float deg, Vec3& out) = 0;
  // 0x114f680 (also inlined at the fan's early out): [[actor+0x48]+0x2f8] has component 0xb2188d0.
  virtual bool HasZipComponent() = 0;
  // +0x246 mode: the perch entity's zip point (0x1433dda50, 0x28a8970, 0x378800); false when none.
  virtual bool Perch(PerchTarget& p) = 0;
};

// 0x1457040(out, targeting+0x54, h), called with h = -1 by 0x11512e0: the origin of the auto-dive probes and the fan.
// k = h < 0 ? 0.4 (.data 0x99e83a4) : h. With +0x237 or +0x238: hero pos + (k + 0.2) * plane +0x214; with +0x235:
// hero pos + 0.25 * plane and y + (k + 0.5) (.data 0x99e83a8); else hero pos with y + (k + 0.5).
Vec3 FanOrigin(const TargetingCtx& t, float h);

// 0x114c900: issues the forward probes and the web-zip fan queries from origin (handles in t), or takes the
// perch zip point. Sets fan_pending when the fan was issued.
void Fan(TargetingCtx& t, ZipEntry& e, TargetingFlags& fl, const Vec3& origin, FanWorld& w);

// 0x307ec20: the engine's global xorshift RNG (state at .data 0xc149df8).
uint32_t Rand(uint32_t s[4]);

// 0x114e8b0: builds the fallback web-zip target (entry +0x14a30) from the fan results. Runs only when
// fan_pending. Reads the probes through 0x114d3c0 first.
void FallbackTarget(const TargetingCtx& t, ZipEntry& e, TargetingFlags& fl, FanQueries& q);

// StickWorldDirection 0x144e060 outputs for the aim query (args 1, 0.02, 0.16, 0, 0x4453c00, 0x73420c96, 0, 1, 0).
struct StickQuery {
  Vec3 dir;    // world direction
  float mag;   // stick magnitude
  float ang;   // angle of the stick from the camera forward (radians, signed)
};

// 0x1457950 (out, dir, cam, lim): dir turned into the cone of half-angle lim around the camera's XZ forward:
// the forward rotated about row 1 of BasisFromDir(forward, up) by Sat(angle folded to 90 degrees * 2/pi) * lim,
// signed by the side of dir.
Vec3 StickCone(const Vec3& dir, const Mat4& cam, float lim);

// 0x1148b20: web-zip aim direction. cam: camera matrix (camera vf16; the port uses ctx.cam), f1503f:
// targeting +0x1503f (branch 0x1457950: the stick direction clamped to 10 or 45 degrees around the camera).
Vec3 Aim(const TargetingCtx& t, const Mat4& cam, const Mat4& hero, const StickQuery& stick, bool f1503f);

// Inputs of the flag section of the context snapshot 0x11414b0 (cache = targeting +0x48, HeroPointerCache).
struct ContextInputs {
  uint32_t macro;          // HeroMacroState ([cache+0xa8]) +0x4c; vf+0x60(mask) = (macro & mask) != 0
  uint8_t mover_716;       // MoverStandard ([cache+0xf8]) +0x716
  bool htm;                // HeroTransitionManager [cache+0xb8] present
  bool htm_387d0, htm_389b0, htm_38620;  // 0x11387d0 / 0x11389b0 / 0x1138620 on it
  bool rt_down;            // 0x1056910([cache+0x68], 0xcd07a28, 1)
  bool lt_down;            // 0x1056910([cache+0x68], 0x514d1888, 1)
  uint8_t tracker_76f;     // HeroTraversalTracker ([cache+0x250]) +0x76f
  bool aim_assist;         // 0xf310d0(tracker, 0)
  bool cam_68;             // [cache+0x128] non-null and its +0x68 != 0
  uint8_t tracker_104[0x18];  // tracker +0x104..+0x11b (wall plane, with macro 0x4)
  Vec3 mover_plane;        // MoverStandard vf+0x88 (with macro 0x4000)
  bool comp_b24b850, comp_b247140, comp_b242f10;  // hero actor components (0x29bd860 / 0x29bea20)
  uint32_t tracker_state;  // 0xf2fcd0(tracker), read with comp_b247140
  // With comp_b24b850 (the SwingDriver): Swing_WorldAttachA 0x1339490, floor height +0x580, arc tangent +0x5bc.
  Vec3 swing_attach;
  float swing_floor;
  Vec3 swing_tan;
  float jump_gravity, jump_gravity_target;  // with comp_b247140 (the jump driver): +0x24c, +0x250
};
// 0x11414b0 before its aim call: +0x23c/+0x23d/+0x248, +0x245, +0x242, +0x1503f, +0x243, the macro flags
// (+0x235 4, +0x237 0x4000, +0x238 0x10000, +0x239 0x40000, +0x23b 0x80000, +0x23a 0x100000, +0x234 0x10000000,
// +0x247 0x100), +0x236 and the plane +0x214 (tracker +0x104.. with +0x235, the mover's with +0x237, hero row 2
// with +0x238), +0x246. The aim (0x1148b20) then sees +0x23e..+0x244 of the previous frame.
void ContextFlagsPreAim(TargetingCtx& t, TargetingFlags& fl, const ContextInputs& in);
// After the aim: +0x23e, +0x23f, +0x240 (+0x23f and tracker state 2 or 4), +0x241, +0x244, and the component
// values: swing attach +0x1dc, tangent +0x1e8, floor +0x1f4 (without the swing driver 0, (0, 0, 1), -1e30); jump
// gravity +0x1f8 and +0x1fc (without the jump driver 1, 1).
void ContextFlagsPostAim(TargetingCtx& t, const ContextInputs& in);

// Inputs of the numeric head and the tail of the context snapshot 0x11414b0.
struct ContextNumericInputs {
  Mat4 hero;              // [[targeting+0x10]] hero world matrix (null there: the default transform .data 0xa019980)
  Mat4 cam;               // camera vf+0x88 ([cache+0x108]) world matrix (no camera there: the hero matrix)
  float fov_rad;          // 0x29851a0(0x9efee10, 0): camera FOV in radians, at most 2.44346
  float dt;               // second argument
  uint32_t cfg_9d8, cfg_9dc;  // 0x107df10([cache+0x80]) +0x9d8, +0x9dc
  bool lock;              // HeroAbilityLock [cache+0x60] present
  bool locked_1c, locked_20, locked_21;  // its IsLocked 0x33cf2b0(0x1c / 0x20 / 0x21)
  bool c1c0;              // [cache+0x1c0] present (0x10c9730 on it returns 1)
  float floor;            // 0x145ec70: max of actor y + component +0x4c over active components of class 0xb2622b0
                          // with +0x5d set; -1e30 when none
  uint32_t floor_id;      // id of that actor, 0 when none
  Vec3 vel;               // MoverStandard ([cache+0xf8]) vf+0x80 (r8 0: with platform motion)
  // StickWorldDirection 0x144e060 with the context's arguments (1, 0.02, 0, 0, 0x4453c00, 0x73420c96, 0, 1, 0;
  // the aim query differs in the third, 0.16): direction and magnitude.
  Vec3 stick_dir;
  float stick_mag;
};
// 0x11414b0 up to its velocity section: hero +0x54, camera +0x94, flat camera forward +0x138, FOV +0x144 (degrees),
// transposed camera basis +0xd4, camera copy +0xf8 whose position row +0x128 becomes the targeting origin: the
// camera position (with +0x236 of the previous frame and camera forward y > 0.7 first moved onto the plane through
// the hero along the camera side row) taken to the point of the 100 m camera ray nearest the hero, from the
// nearest in XZ to the nearest in 3D by Sat(NegElevation(forward) * 1.63702 - 1.28571).
void ContextHead(TargetingCtx& t, const ContextNumericInputs& in);
// 0x11414b0's velocity section, after ContextHead: +0x148 velocity, +0x178 speed, +0x17c XZ speed, +0x154 its
// Normalize (hero row 2 below 0.001), +0x160 its XZ direction (hero row 2 when x^2 + z^2 < 0.01), +0x16c the side
// (z, 0, -x) of that, +0x180 NegElevation(+0x154) in degrees; the stick +0x184/+0x1d8, copied to +0x190 and +0x19c,
// and with magnitude below 0.05 the stick from the XZ velocity (above 0.05, else hero transform row 2), +0x190 the
// flat camera forward and +0x19c the flat hero forward; the sides +0x1b4 of +0x184, +0x1c0 and +0x1cc both of +0x190.
void ContextMotion(TargetingCtx& t, const ContextNumericInputs& in);
// 0x11414b0 after its flag section: +0x22c, +0x230, the gather locks +0x250 (lock 0x1c and +0x254 < 0.0001),
// +0x251 (lock 0x20, cleared with [cache+0x1c0]), +0x252 (lock 0x21), +0x200/+0x204, and the skip timer
// (counts down by dt; at dt or below it becomes -1 and clears the skipped entity).
void ContextTail(TargetingCtx& t, const ContextNumericInputs& in);
// 0x114f520: skip entity id (packed handle) for time seconds, at least 0.0001. Its only caller is 0x1204a40, the
// exit from BeamIdle, BeamMove and DynamicSplineMove (id = the perched entity, time 1.25).
void SkipTarget(TargetingCtx& t, uint32_t id, float time);

}  // namespace msm2::zip
