// SkinManagerBase 365d4f0 maps suit/head model joints onto the animated body's rig;
// 365ff40 copies matches and places unmatched branch trees with 2b12a70/2b12ab0.
#pragma once
#include <span>
#include <vector>

#include "msm2/pose.h"

namespace msm2::pose {

class SkinBinding {
 public:
  struct Match { uint16_t joint, source; uint32_t hash; };
  struct Tree { uint16_t joint, source; Matrix local; };
  SkinBinding(const Rig& source, const Rig& target, bool mirrored = false);
  // Keep the target's prior entity matrices: the native update leaves unmapped
  // branches intact and right-multiplies a tree's existing descendants by its delta.
  // mirror is the native SkinManager world mirror matrix when mirrored=true.
  void Apply(std::span<const Matrix> source, std::span<Matrix> target, const Matrix* mirror = nullptr) const;
  std::span<const Match> Matches() const { return matches_; }
  std::span<const Tree> Trees() const { return trees_; }
  std::span<const uint16_t> Unmapped() const { return unmapped_; }

 private:
  const Rig& source_;
  const Rig& target_;
  bool mirrored_;
  std::vector<Match> matches_;
  std::vector<Tree> trees_;
  std::vector<uint16_t> unmapped_;
};
static_assert(sizeof(SkinBinding::Match) == 8);
static_assert(sizeof(SkinBinding::Tree) == 0x44);

}  // namespace msm2::pose
