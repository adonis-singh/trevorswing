// Simulation-owned SkinManager part matrices: native binding, cloth, and retained
// prior output. Rendering consumes these model-space matrices before inverse bind.
#pragma once
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "msm2/cloth.h"
#include "msm2/cloth_gravity.h"
#include "msm2/skin_binding.h"
#include "msm2/suits.h"

namespace msm2::pose {

struct WindUpdate {
  uint32_t slot;
  cloth::WindSource source;
};

class PartPose {
 public:
  // Source must outlive this part. Creation receives the native PhysicsComponent
  // settings and gravity command; it does not invent Hero manager inputs/messages.
  PartPose(const Rig& source, std::vector<uint8_t> model, uint64_t assetId, uint16_t flags,
           std::span<const Matrix> sourceJoints, const Matrix& actor,
           const cloth::PhysicsConfig& physics, const cloth::Gravity& gravity,
           const cloth::Calls& calls = cloth::lifted());
  PartPose(const PartPose&) = delete;
  // Call once per simulation step even when no frame is drawn. An absent gravity
  // command and omitted wind slots preserve their native no-write semantics.
  size_t Advance(std::span<const Matrix> sourceJoints, const Matrix& actor, float dt,
                 const std::optional<cloth::Gravity>& gravity, std::span<const WindUpdate> wind,
                 const Matrix* mirror = nullptr);
  const Rig& ModelRig() const { return rig_; }
  std::span<const Matrix> Current() const { return current_; }
  std::span<const Matrix> Previous() const { return previous_; }
  bool HasCloth() const { return bool(cloth_); }

 private:
  Rig rig_;
  SkinBinding binding_;
  uint16_t flags_;
  std::vector<Matrix> current_, previous_;
  // Destroy before current_, whose stable storage the native model instance borrows.
  std::unique_ptr<cloth::Rig> cloth_;
};

class SuitPose {
 public:
  // Owns the source skeleton by installed asset id, so a later GraphSwingAnim
  // replacement cannot leave borrowed rigs dangling. Part order is SuitLook order.
  SuitPose(const assets::Archives& archives, const Rig& source, const SuitLook& look,
           std::span<const Matrix> sourceJoints, const Matrix& actor,
           const cloth::PhysicsConfig& physics, const cloth::Gravity& gravity);
  SuitPose(const SuitPose&) = delete;
  size_t Advance(std::span<const Matrix> sourceJoints, const Matrix& actor, float dt,
                 const std::optional<cloth::Gravity>& gravity, std::span<const WindUpdate> wind,
                 const Matrix* mirror = nullptr);
  size_t Parts() const { return parts_.size(); }
  const PartPose& Part(size_t index) const { return *parts_.at(index); }
  const std::string& Path(size_t index) const { return paths_.at(index); }
  uint64_t SourceAssetId() const { return source_.AssetId(); }

 private:
  Rig source_;
  std::vector<std::string> paths_;
  std::vector<std::unique_ptr<PartPose>> parts_;
};

}  // namespace msm2::pose
