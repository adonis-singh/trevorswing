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
  // Native part+754 bits:2 swaps mirror pairs;4000 places each match's contiguous subtree.
  // Other SkinManager part modes (alternate source/locators/material updates) are outside this pose API.
  SkinBinding(const Rig& source, const Rig& target, uint16_t flags = 0);
  // Keep the target's prior entity matrices: the native update leaves unmapped
  // branches intact and right-multiplies a tree's existing descendants by its delta.
  // mirror is the native SkinManager world mirror matrix with bit2; actor is the
  // shared source/part world matrix with bit4000 (locator-attached parts require their native attachment path).
  void Apply(std::span<const Matrix> source, std::span<Matrix> target, const Matrix* mirror = nullptr,
             const Matrix* actor = nullptr) const;
  std::span<const Match> Matches() const { return matches_; }
  std::span<const Tree> Trees() const { return trees_; }
  std::span<const uint16_t> Unmapped() const { return unmapped_; }

 private:
  const Rig& source_;
  const Rig& target_;
  uint16_t flags_;
  std::vector<Match> matches_;
  std::vector<Tree> trees_;
  std::vector<uint16_t> unmapped_;
};
static_assert(sizeof(SkinBinding::Match) == 8);
static_assert(sizeof(SkinBinding::Tree) == 0x44);

}  // namespace msm2::pose
