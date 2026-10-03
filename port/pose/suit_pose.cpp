#include "msm2/suit_pose.h"

#include <stdexcept>

namespace msm2::pose {
namespace {
Matrix identity() {
  Matrix m{};
  for (size_t i = 0; i < 4; ++i) m.m[i][i] = 1;
  return m;
}
uint64_t sourceAsset(const Rig& rig) {
  if (!rig.AssetId()) throw std::invalid_argument("suit pose: source requires installed asset id");
  return rig.AssetId();
}
bool clothModel(const assets::Dat1& model) {
  // 365dfe3..365e000 requires both model+150 hclClothContainer and +168 remap.
  if (!model.Has(0xEFD92E68) || !model.Has(0x5A39FAB7)) return false;
  const havok::Tagfile tag(model.Section(0xEFD92E68));
  for (const auto& item : tag.items())
    if (item.flags == 0x10 && tag.types()[item.type].name == "hclClothContainer") return true;
  return false;
}
void gravity(cloth::Rig& rig, const cloth::Gravity& command) {
  rig.setGravity(command.source, command.joint, command.jointSpace);
}
}  // namespace

PartPose::PartPose(const Rig& source, std::vector<uint8_t> model, uint64_t assetId, uint16_t flags,
                   std::span<const Matrix> sourceJoints, const Matrix& actor,
                   const cloth::PhysicsConfig& physics, const cloth::Gravity& initialGravity,
                   const cloth::Calls& calls)
    : rig_(std::move(model), assetId), binding_(source, rig_, flags), flags_(flags) {
  const assets::Dat1 data(rig_.Asset());
  Commands bind(0x2000, 0x32, 0);
  bind.Empty(0, 0);
  bind.Finish();
  current_ = Run(bind, rig_, identity()).model;
  const bool placed = binding_.Initialize(sourceJoints, current_, SkinBinding::InitialJoints(data));
  if (clothModel(data)) {
    const auto config = cloth::PartConfig(physics, placed);
    cloth_ = std::make_unique<cloth::Rig>(calls, data, &current_[0].m[0][0], current_.size(),
                                        &actor.m[0][0], config);
    gravity(*cloth_, initialGravity);
  }
  previous_ = current_;
}

size_t PartPose::Advance(std::span<const Matrix> sourceJoints, const Matrix& actor, float dt,
                         const std::optional<cloth::Gravity>& command, std::span<const WindUpdate> wind,
                         const Matrix* mirror) {
  previous_ = current_;
  binding_.Apply(sourceJoints, current_, flags_ & 2 ? mirror : nullptr, flags_ & 0x4000 ? &actor : nullptr);
  if (!cloth_) return 0;
  if (command) gravity(*cloth_, *command);
  for (const auto& update : wind) cloth_->setWind(update.slot, update.source);
  return cloth_->step(&actor.m[0][0], dt);
}

SuitPose::SuitPose(const assets::Archives& archives, const Rig& source, const SuitLook& look,
                   std::span<const Matrix> sourceJoints, const Matrix& actor,
                   const cloth::PhysicsConfig& physics, const cloth::Gravity& initialGravity)
    : source_(archives.Extract(sourceAsset(source)), source.AssetId()) {
  for (const auto& part : look.parts) {
    paths_.push_back(part.model.ends_with(".actor") ? assets::ActorModel(archives, part.model) : part.model);
    const uint64_t id = assets::AssetId(paths_.back());
    parts_.push_back(std::make_unique<PartPose>(source_, archives.Extract(id), id, part.skinFlags,
                                              sourceJoints, actor, physics, initialGravity));
  }
}

size_t SuitPose::Advance(std::span<const Matrix> sourceJoints, const Matrix& actor, float dt,
                         const std::optional<cloth::Gravity>& command, std::span<const WindUpdate> wind,
                         const Matrix* mirror) {
  size_t tasks = 0;
  for (const auto& part : parts_) tasks += part->Advance(sourceJoints, actor, dt, command, wind, mirror);
  return tasks;
}
}  // namespace msm2::pose
