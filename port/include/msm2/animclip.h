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
