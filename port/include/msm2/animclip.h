// MSM2's .animclip (asset magic 0x41DFFB44), bit-packed codec (flags & 0x2011): AnimClip init 0x28b6a50 and the
// interpolating sampler 0x28c5340, which the sample dispatcher 0x28c5b40 runs for flags bit 0 without bits 15 and 19.
// Spider-Man2.exe v1.131.0.0; layout in docs/re/anim.md (Clip decoding).
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace msm2::assets {

// One sampled joint, the 48 bytes 0x28c5340 writes. denominator and exponent are the integer pose's scale
// denominator and translation exponent words, left as they were; padding joints have 1.0f and 0 there.
struct JointPose {
  float scale[3];
  uint32_t denominator;
  float rot[4];  // x, y, z, w
  float trans[3];
  uint32_t exponent;
};

class AnimClip {
 public:
  // asset: as Archives::Extract returns it; the bulk frames (DAT1 section 0x02EA708A) follow the clip's DAT1 when the
  // clip has them, otherwise the resident frames (0x8A9598E1) are sampled.
  explicit AnimClip(std::vector<uint8_t> asset);

  uint32_t flags;
  float fps, duration;
  uint16_t joints, frames;
  std::span<const uint32_t> JointHashes() const { return hashes_; }

  // Pose at t seconds: out gets the joints rounded up to 4 (identity padding), mask one byte per out joint (0xff,
  // the clip's mask value, 0 for padding). A clip without joints gives none (0x28c5b40 writes only the index end).
  void Sample(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const;

 private:
  std::vector<uint8_t> asset_;
  std::span<const uint32_t> hashes_;
  std::span<const uint8_t> base_;      // joints x 16 B, overrides x 32 B, masks x 4 B
  std::span<const uint32_t> offsets_;  // byte offset into the integer pose per channel
  std::span<const uint8_t> widths_;    // bits - 1 (low nibble), shift (high nibble)
  std::span<const uint8_t> stream_;
  uint16_t overrides_, masks_;
  uint32_t frameBytes_;
  uint16_t streamFrames_;
  float streamFps_;
};

}  // namespace msm2::assets
