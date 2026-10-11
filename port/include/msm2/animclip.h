// MSM2's .animclip (asset magic 0x41DFFB44), bit-packed codec (flags & 0x2011): AnimClip init 0x28b6a50 and the two
// samplers of flags bit 0 without bits 15 and 19: 0x28c5340 (dispatcher 0x28c5b40) and 0x28c4660 (dispatcher
// 0x28c4450, the one the pose ops 2 and 3 run unless their flags bit 0 is set).
// Spider-Man2.exe v1.131.0.0; layout in docs/re/anim.md (Clip decoding).
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "msm2/math.h"

namespace msm2::assets {

// One sampled joint, the 48 bytes the samplers write. Sample leaves denominator and exponent as the integer pose's
// words; padding joints have 1.0f and 0 there.
struct JointPose {
  float scale[3];
  uint32_t denominator;
  float rot[4];  // x, y, z, w
  float trans[3];
  uint32_t exponent;
};

// A named curve of a clip (the "variables" the clip's graph publishes: the camera clips carry the lens 0x3ea1c1a6 and four depth-of-field values). Section
// 0x14014cb6 holds 40-byte records over the key data of section 0x116eb684; 0x28b6a50 rewrites each record in place. File record: u32 hash at +0, u8 components at
// +0x14, u8 flags at +0x15, u16 key count at +0x20, u32 data offset at +0x10 into the key section. Flags bit 0: uniformly spaced keys (the clip's frame rate),
// Catmull-Rom (0x28bc1a0); bit 1: timed keys (0x28bbcd0, not ported: Fail). All 1367 camera clips of the install have bit 0 and one component per key.
struct ClipVariable {
  uint32_t hash;
  uint8_t flags, components;
  uint16_t keys;
  const float* data;  // keys * components floats
};

// 0x28bbc80 / 0x28bc1a0: the curve at t seconds (out gets 4 floats, the components not written 0). clipFlags are the clip header's +8 (bit 5: loops), fps and duration its
// +0xc / +0x10: t is clamped to 0 .. duration (vmaxss, vminss), times fps, floor and fraction; Catmull-Rom over the keys around the floor (clamped at both ends, or wrapped in a
// looping clip). Components above 4 are not ported (the original writes past its 16-byte result).
void SampleClipVariable(float out[4], uint32_t clipFlags, float fps, float duration, const ClipVariable& v, float t);

class AnimClip {
 public:
  // Which frames 0x28b8c60 samples: the bulk part's (DAT1 section 0x02EA708A after the clip's DAT1, at the header's
  // frames and fps) while the record's +0xb0 holds it, else the resident ones (0x8A9598E1, resident frames +0x3e at
  // resident fps +0x40). MSM2 streams a clip's bulk part in and out at run time (scaled_ledge.spec clip_init: no
  // AnimClip_Init gets it; emitted clip records gain and lose +0xb0, dev/claude-qa-emitclip), so a clip is either.
  enum class Frames { kBulk, kResident };
  // asset: as Archives::Extract returns it. kBulk on a clip without a bulk part samples its resident frames, as the
  // engine does (its record's +0xb0 stays null).
  AnimClip(std::vector<uint8_t> asset, Frames part);
  bool HasBulk() const { return hasBulk_; }

  uint32_t flags;
  float fps, duration;
  uint16_t joints, frames;
  std::span<const uint32_t> JointHashes() const { return hashes_; }
  // The built header (section 0x9DF23F77) and the base records (0x2BB5BC8F, null when absent), as 0x28b6a50 keeps
  // them.
  std::span<const uint8_t> Header() const { return header_; }
  // Borrowed installed DAT1/bulk bytes; the owning clip must outlive native track/payload views.
  std::span<const uint8_t> Asset() const { return asset_; }
  const uint8_t* BaseRecords() const { return base_.data(); }
  // The root motion track (section 0xE08AA35F: u8 packing, u8 flags, u16 records, ...), empty when absent.
  std::span<const uint8_t> Motion() const { return motion_; }
  // The clip's variable curves in record order (section 0x14014cb6; 0x28b6a50 keeps at most 0x40 for the output table).
  std::span<const ClipVariable> Variables() const { return variables_; }
  // The first of the first 0x40 records named hash sampled at t (0x28cbff0 over the table 0x293c220 builds); false when the clip has none.
  bool Variable(uint32_t hash, float t, float out[4]) const;

  // Pose at t seconds: out gets the joints rounded up to 4 (identity padding), mask one byte per out joint (0xff,
  // the clip's mask value, 0 for padding). A clip without joints gives none (0x28c5b40 writes only the index end).
  void Sample(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const;
  // The same pose from 0x28c4660: reciprocals and square roots from rcpps / rsqrtps, and the denominator and exponent
  // words lerped and scaled like the others.
  void SampleSimd(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const;

 private:
  // 0x28b8c60, the base pose and 0x28c4100: the integer poses of the two frames around t (12 words per joint, rounded up
  // to 4 joints, padding zero), the mask, and the fraction between the frames. The base pose is 0x28c5c40's when vector
  // is set (overrides and exponent sign-extended, no scale for shifts of 32 and more), otherwise 0x28c5e70's.
  sf IntegerPose(float t, bool vector, std::vector<int32_t>& a, std::vector<int32_t>& b, std::vector<uint8_t>& mask) const;

  std::vector<uint8_t> asset_;
  std::span<const uint8_t> header_;
  std::span<const uint32_t> hashes_;
  std::span<const uint8_t> base_;      // joints x 16 B, overrides x 32 B, masks x 4 B
  std::span<const uint8_t> motion_;
  std::vector<ClipVariable> variables_;
  std::span<const uint32_t> offsets_;  // byte offset into the integer pose per channel
  std::span<const uint8_t> widths_;    // bits - 1 (low nibble), shift (high nibble)
  std::span<const uint8_t> stream_;
  uint16_t overrides_, masks_;
  uint32_t frameBytes_;
  uint16_t streamFrames_;
  float streamFps_;
  bool hasBulk_;
};

}  // namespace msm2::assets
