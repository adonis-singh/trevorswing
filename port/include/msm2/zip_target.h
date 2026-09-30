// MSM2 web-zip targeting (HeroTraversalTargeting, the part used by the air web zip). RE notes:
// docs/re/webzip.md section 3. Offsets are from the targeting object; mirrored ranges load from recorded dumps.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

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
  Vec3 u16c;              // +0x16c
  float speed, speed_xz;  // +0x178, +0x17c
  float elev_deg;         // +0x180
  Vec3 stick_dir;         // +0x184
  Vec3 u190, u19c;        // +0x190, +0x19c
  Vec3 aim;               // +0x1a8
  uint8_t u1b4[0x1d8 - 0x1b4];
  float stick_mag;        // +0x1d8
  uint8_t u1dc[0x214 - 0x1dc];
  Vec3 plane_n;           // +0x214 (wall normal when f235, 0x11414b0)
  uint8_t u220[0x234 - 0x220];
  uint8_t f234, f235, f236, f237, f238, f239, f23a, f23b, f23c, f23d, f23e, f23f;
  uint8_t f240, f241, f242, f243, f244, f245, f246, f247;
  uint8_t u248[0x264 - 0x248];
  uint32_t fan[6][6];     // +0x264 collision handles of the web-zip fan: [row][pair*2 + side]
  uint32_t probe_ray;     // +0x2f4 forward ray
  uint32_t probe_sweep;   // +0x2f8 forward sweep
  uint32_t u2fc;
};
static_assert(offsetof(TargetingCtx, hero) == 0x54 - 0x40 && offsetof(TargetingCtx, cam) == 0x94 - 0x40 &&
              offsetof(TargetingCtx, cam_fwd_xz) == 0x138 - 0x40 && offsetof(TargetingCtx, vel) == 0x148 - 0x40 &&
              offsetof(TargetingCtx, stick_dir) == 0x184 - 0x40 && offsetof(TargetingCtx, aim) == 0x1a8 - 0x40 &&
              offsetof(TargetingCtx, stick_mag) == 0x1d8 - 0x40 && offsetof(TargetingCtx, plane_n) == 0x214 - 0x40 &&
              offsetof(TargetingCtx, f234) == 0x234 - 0x40 && offsetof(TargetingCtx, f246) == 0x246 - 0x40 &&
              offsetof(TargetingCtx, fan) == 0x264 - 0x40 && offsetof(TargetingCtx, probe_ray) == 0x2f4 - 0x40 &&
              sizeof(TargetingCtx) == 0x300 - 0x40);

// Target entry (0x130): the web-zip fallback entry at targeting +0x14a30; the same layout is used by the
// zip point list at +0x13410.
struct ZipEntry {
  uint32_t type;          // +0x00 (0x12 for a zip-to-perch entry, 0 for the fan result)
  uint8_t u04[0x9c - 0x04];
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

// Targeting +0x15030..+0x15044.
struct TargetingFlags {
  uint8_t u0, u1;
  uint8_t fan_pending;    // +0x15032 fan issued, results not read yet
  uint8_t fan_mode;       // +0x15033 +0x246 at issue time
  uint8_t u4[0xf - 0x4];
  uint8_t f1503f;         // +0x1503f
  uint32_t u10;           // +0x15040
};
static_assert(offsetof(TargetingFlags, fan_pending) == 2 && offsetof(TargetingFlags, f1503f) == 0xf &&
              sizeof(TargetingFlags) == 0x14);

// First hit record of a collision query result (the game's result holds an array; only hit 0 is read).
struct HitRecord {
  uint8_t u00[4];
  uint32_t flags;         // +0x04 (0x2bf1880)
  uint32_t ent;           // +0x08 entity handle (24 bits) and a table tag in the top byte
  uint8_t u0c[0x18 - 0x0c];
  Vec3 pos;               // +0x18 (0x2bf1a40)
  uint8_t u24[0x40 - 0x24];
};
static_assert(offsetof(HitRecord, pos) == 0x18 && sizeof(HitRecord) == 0x40);

// World queries read by the fallback target: results of the queries issued by the fan, in the order the
// original reads them.
struct FanQueries {
  // 0x2beea10: result of the query whose handle is at `handle` (0..35 fan[row][col], 36 probe_ray,
  // 37 probe_sweep); nullptr when the query has no hit. Consumes the handle.
  virtual const HitRecord* Result(int handle) = 0;
  // 0x2bf17e0: entity id of a hit (0 when none or excluded).
  virtual uint32_t HitId(const HitRecord& h) = 0;
};

// 0x307ec20: the engine's global xorshift RNG (state at .data 0xc149df8).
uint32_t Rand(uint32_t s[4]);

// 0x114e8b0: builds the fallback web-zip target (entry +0x14a30) from the fan results. Runs only when
// fan_pending. Reads the probes through 0x114d3c0 first.
void FallbackTarget(const TargetingCtx& t, ZipEntry& e, TargetingFlags& fl, FanQueries& q, uint32_t rng[4]);

// StickWorldDirection 0x144e060 outputs for the aim query (args 1, 0.02, 0.16, 0, 0x4453c00, 0x73420c96, 0, 1, 0).
struct StickQuery {
  Vec3 dir;    // world direction
  float mag;   // stick magnitude
  float ang;   // angle of the stick from the camera forward (radians, signed)
};

// 0x1148b20: web-zip aim direction. cam: camera matrix (camera vf16; the port uses ctx.cam), f1503f:
// targeting +0x1503f. The +0x1503f branch (0x1457950) is not ported and traps.
Vec3 Aim(const TargetingCtx& t, const Mat4& cam, const Mat4& hero, const StickQuery& stick, bool f1503f);

}  // namespace msm2::zip
